// Copyright (c) 2026 @drclcomputers. All rights reserved.
//
// This work is licensed under the terms of the MIT license.
// For a copy, see <https://opensource.org/licenses/MIT>.

#ifndef AHCI_H
#define AHCI_H

#include "lib/core.h"

/*
 * SATA disks on an AHCI controller (PCI class 01h 06h 01h: Intel ICH6 and
 * on, AMD, most SATA chips since ~2004. Used by drivers/ata.c: its disks join
 * the IDE ones as HDA/HDB, the rest of ASMOS sees no difference.
 *
 * Polled, no interrupts: one command slot a port, DMA through a 64 KB
 * buffer in the kernel's memory (an app's pages aren't where they seem),
 * 48-bit READ/WRITE DMA EXT. The BIOS hands the controller over first
 * (BIOS/OS handoff); each port with a disk is stopped and set up again.
 * SATA CD/DVD drives (ATAPI on AHCI) are not used.
 */

#define AHCI_MAX_DISKS 4
#define AHCI_MAX_SECTORS 128 /* in one command (the 64 KB buffer) */

/* find the controller */
int ahci_init(void);
const char *ahci_desc(void);
bool ahci_identify(int disk, uint16_t id[256]);
bool ahci_transfer(int disk, uint32_t lba, int count, void *buf, bool write);
bool ahci_command(int disk, uint8_t cmd, uint32_t ms);

#endif
