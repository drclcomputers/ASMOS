// Copyright (c) 2026 @drclcomputers. All rights reserved.
//
// This work is licensed under the terms of the MIT license.
// For a copy, see <https://opensource.org/licenses/MIT>.

/* AHCI (Serial ATA AHCI 1.3): the controller's registers are memory (its
 * BAR 5, "ABAR"), each port has a command list (its slot 0 used), a place
 * for the FISes the disk sends back, and a command table: the command
 * (a register FIS) and where the data goes (one PRD: the bounce buffer).
 * Writing the slot's bit to PxCI starts it; the bit clears when done, or
 * PxIS.TFES says it failed. */

#include "drivers/ahci.h"
#include "drivers/pci.h"
#include "lib/alloc.h"
#include "lib/memory.h"
#include "lib/string.h"
#include "lib/time.h"
#include "lib/vmm.h"

// the registers

#define HBA_CAP 0x00
#define HBA_GHC 0x04
#define HBA_PI 0x0C
#define HBA_VS 0x10
#define HBA_CAP2 0x24
#define HBA_BOHC 0x28

#define CAP_SSS (1u << 27) /* staggered spin-up: SUD spins a disk up */
#define GHC_AE (1u << 31)  /* AHCI mode (not the IDE-like one) */
#define GHC_IE (1u << 1)
#define CAP2_BOH 1u        /* BIOS/OS handoff */
#define BOHC_BOS 1u        /* the BIOS owns it */
#define BOHC_OOS (1u << 1) /* the OS wants it */
#define BOHC_BB (1u << 4)  /* the BIOS is busy finishing */

#define PX(p, r) (0x100u + (uint32_t)(p) * 0x80u + (r))
#define PX_CLB 0x00
#define PX_CLBU 0x04
#define PX_FB 0x08
#define PX_FBU 0x0C
#define PX_IS 0x10
#define PX_IE 0x14
#define PX_CMD 0x18
#define PX_TFD 0x20
#define PX_SIG 0x24
#define PX_SSTS 0x28
#define PX_SERR 0x30
#define PX_CI 0x38

#define CMD_ST 1u
#define CMD_SUD (1u << 1)
#define CMD_POD (1u << 2)
#define CMD_FRE (1u << 4)
#define CMD_FR (1u << 14)
#define CMD_CR (1u << 15)
#define IS_TFES (1u << 30) /* the disk said ERR */
#define TFD_BSY 0x80
#define TFD_DRQ 0x08
#define TFD_ERR 0x01

#define SIG_ATA 0x00000101u /* a disk (0xEB140101: ATAPI) */

#ifdef AHCI_MODEL
uint32_t ahci_model_rd(uint32_t off);
void ahci_model_wr(uint32_t off, uint32_t v);
#define rd ahci_model_rd
#define wr ahci_model_wr
#else
static volatile uint8_t *s_abar;
static uint32_t rd(uint32_t off) {
    return *(volatile uint32_t *)(s_abar + off);
}
static void wr(uint32_t off, uint32_t v) {
    *(volatile uint32_t *)(s_abar + off) = v;
}
#endif

typedef struct __attribute__((packed)) {
    uint16_t flags; /* 0-4: the FIS's length in dwords; 6: a write */
    uint16_t prdtl; /* PRD entries */
    uint32_t prdbc; /* bytes moved (the controller writes it) */
    uint32_t ctba, ctbau;
    uint32_t rsv[4];
} cmd_hdr_t;

typedef struct __attribute__((packed)) {
    uint32_t dba, dbau, rsv;
    uint32_t dbc;
} prd_t;

#define MEM_CL 0x000
#define MEM_FIS 0x400
#define MEM_CT 0x500

static struct {
    int port;
    uint8_t *mem;
} s_disk[AHCI_MAX_DISKS];
static int s_ndisks;
static uint8_t *s_bounce;
static uint32_t s_cap;
static char s_desc[48];

/* the kernel's memory is mapped 1:1: its address is where it is */
static uint32_t phys(const void *p) { return (uint32_t)(uintptr_t)p; }

static bool wait_clear(uint32_t reg, uint32_t mask, uint32_t ms) {
    uint32_t t0 = time_millis();
    do {
        if (!(rd(reg) & mask))
            return true;
    } while (time_millis() - t0 < ms);
    return false;
}

// a port
static bool port_stop(int p) {
    uint32_t c = rd(PX(p, PX_CMD));
    if (c & (CMD_ST | CMD_CR)) {
        wr(PX(p, PX_CMD), c & ~CMD_ST);
        if (!wait_clear(PX(p, PX_CMD), CMD_CR, 500))
            return false;
    }
    c = rd(PX(p, PX_CMD));
    if (c & (CMD_FRE | CMD_FR)) {
        wr(PX(p, PX_CMD), c & ~CMD_FRE);
        if (!wait_clear(PX(p, PX_CMD), CMD_FR, 500))
            return false;
    }
    return true;
}

static bool port_start(int p, uint8_t *mem) {
    if (!port_stop(p))
        return false;
    wr(PX(p, PX_CLB), phys(mem + MEM_CL));
    wr(PX(p, PX_CLBU), 0);
    wr(PX(p, PX_FB), phys(mem + MEM_FIS));
    wr(PX(p, PX_FBU), 0);
    wr(PX(p, PX_SERR), 0xFFFFFFFFu);
    wr(PX(p, PX_IS), 0xFFFFFFFFu);
    wr(PX(p, PX_IE), 0);
    uint32_t c = rd(PX(p, PX_CMD)) | CMD_POD | CMD_FRE;
    if (s_cap & CAP_SSS)
        c |= CMD_SUD;
    wr(PX(p, PX_CMD), c);
    if (!wait_clear(PX(p, PX_TFD), TFD_BSY | TFD_DRQ, 2000))
        return false;
    wr(PX(p, PX_CMD), rd(PX(p, PX_CMD)) | CMD_ST);
    return true;
}

static bool port_cmd(int k, uint8_t cmd, uint32_t lba, uint16_t count,
                     uint32_t bytes, bool write, uint32_t ms) {
    int p = s_disk[k].port;
    uint8_t *mem = s_disk[k].mem;
    cmd_hdr_t *h = (cmd_hdr_t *)(mem + MEM_CL);
    uint8_t *ct = mem + MEM_CT;
    prd_t *prd = (prd_t *)(ct + 0x80);
    memset(ct, 0, 0x80 + sizeof(prd_t));
    ct[0] = 0x27;
    ct[1] = 0x80;
    ct[2] = cmd;
    ct[4] = (uint8_t)lba;
    ct[5] = (uint8_t)(lba >> 8);
    ct[6] = (uint8_t)(lba >> 16);
    ct[7] = 0x40;
    ct[8] = (uint8_t)(lba >> 24);
    ct[12] = (uint8_t)count;
    ct[13] = (uint8_t)(count >> 8);
    if (bytes) {
        prd->dba = phys(s_bounce);
        prd->dbc = bytes - 1;
    }
    memset(h, 0, sizeof(*h));
    h->flags = (uint16_t)(5 | (write ? 1u << 6 : 0)); /* 5 dwords */
    h->prdtl = bytes ? 1 : 0;
    h->ctba = phys(ct);
    if (!wait_clear(PX(p, PX_TFD), TFD_BSY | TFD_DRQ, 1000))
        return false;
    wr(PX(p, PX_IS), 0xFFFFFFFFu);
    wr(PX(p, PX_CI), 1);
    uint32_t t0 = time_millis();
    while (rd(PX(p, PX_CI)) & 1) {
        if (rd(PX(p, PX_IS)) & IS_TFES)
            break;
        if (time_millis() - t0 > ms)
            break;
    }
    bool ok = !(rd(PX(p, PX_CI)) & 1) && !(rd(PX(p, PX_IS)) & IS_TFES) &&
              !(rd(PX(p, PX_TFD)) & TFD_ERR);
    if (!ok)
        port_start(p, mem);
    return ok;
}

// the controller
static void handoff(void) {
    if (!(rd(HBA_CAP2) & CAP2_BOH))
        return;
    wr(HBA_BOHC, rd(HBA_BOHC) | BOHC_OOS);
    wait_clear(HBA_BOHC, BOHC_BOS, 50);
    if (rd(HBA_BOHC) & BOHC_BB)
        wait_clear(HBA_BOHC, BOHC_BB, 2000);
}

int ahci_init(void) {
    s_ndisks = 0;
    s_desc[0] = 0;
    const pci_dev_t *dev = pci_find_class(0x01, 0x06, 0);
    if (!dev || dev->prog_if != 0x01)
        return 0;
    uint32_t abar = dev->bar[5] & ~0xFu;
    if (!abar || (dev->bar[5] & 1)) /* (an I/O BAR: not AHCI) */
        return 0;
#ifndef AHCI_MODEL
    if (vmm_enabled() && !vmm_map_device(abar, 0x1100))
        return 0;
    s_abar = (volatile uint8_t *)(uintptr_t)abar;
#endif
    pci_enable(dev, false, true, true); /* memory, bus master (its DMA) */
    s_bounce = (uint8_t *)kmalloc_aligned(AHCI_MAX_SECTORS * 512, 4096);
    if (!s_bounce)
        return 0;
    handoff();
    wr(HBA_GHC, rd(HBA_GHC) | GHC_AE);
    wr(HBA_GHC, (rd(HBA_GHC) | GHC_AE) & ~GHC_IE);
    s_cap = rd(HBA_CAP);
    uint32_t pi = rd(HBA_PI);
    for (int p = 0; p < 32 && s_ndisks < AHCI_MAX_DISKS; p++) {
        if (!(pi & (1u << p)))
            continue;
        uint32_t ssts = rd(PX(p, PX_SSTS));
        if ((ssts & 0x0F) != 3 || ((ssts >> 8) & 0x0F) != 1)
            continue;
        if (rd(PX(p, PX_SIG)) != SIG_ATA)
            continue; /* (a CD/DVD drive, a port multiplier) */
        uint8_t *mem = (uint8_t *)kmalloc_aligned(4096, 4096);
        if (!mem)
            break;
        memset(mem, 0, 4096);
        if (!port_start(p, mem)) {
            kfree(mem);
            continue;
        }
        s_disk[s_ndisks].port = p;
        s_disk[s_ndisks].mem = mem;
        s_ndisks++;
    }
    uint32_t vs = rd(HBA_VS);
    snprintf(s_desc, sizeof(s_desc), "AHCI %u.%u %04X:%04X, %d disk%s",
             (unsigned)(vs >> 16), (unsigned)((vs >> 8) & 0xFF), dev->vendor,
             dev->device, s_ndisks, s_ndisks == 1 ? "" : "s");
    return s_ndisks;
}

const char *ahci_desc(void) { return s_desc; }

bool ahci_identify(int k, uint16_t id[256]) {
    if (k < 0 || k >= s_ndisks || !port_cmd(k, 0xEC, 0, 0, 512, false, 2000))
        return false;
    memcpy(id, s_bounce, 512);
    return true;
}

bool ahci_transfer(int k, uint32_t lba, int count, void *buf, bool write) {
    if (k < 0 || k >= s_ndisks || count < 1 || count > AHCI_MAX_SECTORS)
        return false;
    uint32_t bytes = (uint32_t)count * 512;
    if (write)
        memcpy(s_bounce, buf, bytes);
    if (!port_cmd(k, write ? 0x35 : 0x25, lba, (uint16_t)count, bytes, write,
                  5000))
        return false;
    if (!write)
        memcpy(buf, s_bounce, bytes);
    return true;
}

bool ahci_command(int k, uint8_t cmd, uint32_t ms) {
    return k >= 0 && k < s_ndisks && port_cmd(k, cmd, 0, 0, 0, false, ms);
}
