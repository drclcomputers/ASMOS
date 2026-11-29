/* (the PCI calls are the tests' own: no devices.)
 * hdtest and atapitest link the kernel's drivers/ata.c, which asks
 * drivers/ahci.c for SATA disks. Here there is no PCI bus: no controller,
 * no AHCI disks (ahcitest.c is the one with a model controller). */
#include "drivers/pci.h"
#include <stdbool.h>
#include <stdint.h>

bool vmm_enabled(void) { return false; }
bool vmm_map_device(uint32_t phys, uint32_t size) {
    (void)phys;
    (void)size;
    return false;
}
void *kmalloc_aligned(uint32_t size, uint32_t align) {
    (void)size;
    (void)align;
    return 0;
}
void kfree(void *p) { (void)p; }
