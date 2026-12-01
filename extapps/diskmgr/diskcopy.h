// Copyright (c) 2026 @drclcomputers. All rights reserved.
//
// This work is licensed under the terms of the MIT license.
// For a copy, see <https://opensource.org/licenses/MIT>.

#ifndef DISKMGR_DISKCOPY_H
#define DISKMGR_DISKCOPY_H

/*
 * Disk Copy: every sector of a disk, not its files, so a copy is exact (a
 * floppy that starts a computer still does). From and to a floppy drive, a
 * whole hard disk, or an image file (.IMG, on any volume). One floppy
 * drive for both: the disk is read in as big pieces as memory allows, with
 * a swap each time. A floppy that isn't formatted (or as another size) is
 * formatted track by track as it is written.
 *
 * In steps (dc_step, one a frame), so the desktop keeps going. While it
 * runs, writes to the source disk fail (the copy is of the disk as it
 * was) and the destination isn't used by anything else. A hard disk
 * that ASMOS runs from can't be the destination.
 */

#include "fs/fs.h"
#include "lib/core.h"

typedef enum { DC_FLOPPY, DC_DISK, DC_IMAGE } dc_kind_t;

typedef struct {
    dc_kind_t kind;
    uint8_t unit;          /* floppy drive (0, 1) or hard disk (ata unit) */
    char path[FS_PATH_SZ]; /* an image file */
} dc_end_t;

enum {
    DC_READ,     /* reading the source */
    DC_WRITE,    /* writing the destination */
    DC_VERIFY,   /* reading it back */
    DC_SWAP_DST, /* waiting: put the destination floppy in (dc_continue) */
    DC_SWAP_SRC, /* waiting: put the source floppy back */
    DC_DONE,
    DC_FAILED,
};

typedef struct {
    dc_end_t src, dst;
    bool verify;

    int phase;
    uint32_t total; /* sectors */
    int media;      /* a floppy's FDD_MEDIA_ */
    uint32_t done;  /* sectors written */
    uint8_t *buf, *chk;
    uint32_t cap;     /* the buffer, sectors */
    uint32_t at, len; /* the piece in the buffer */
    uint32_t pos;     /* how far the piece is read / written / checked */
    bool swaps;       /* one floppy drive for both */
    fat_file_t f;
    bool f_open;
    int formatted; /* destination tracks formatted on the way */
    const char *err;
} diskcopy_t;

/* checks and starts */
const char *dc_begin(diskcopy_t *c);
int dc_step(diskcopy_t *c);
void dc_continue(diskcopy_t *c);
void dc_cancel(diskcopy_t *c);
void dc_end_name(const dc_end_t *e, char *out, int sz);

#endif
