// Copyright (c) 2026 @drclcomputers. All rights reserved.
//
// This work is licensed under the terms of the MIT license.
// For a copy, see <https://opensource.org/licenses/MIT>.

#ifndef DISKMGR_DM_H
#define DISKMGR_DM_H

#include "drivers/ata.h"
#include "drivers/fdd.h"
#include "fs/fdformat.h"
#include "fs/fs.h"
#include "ui/controls.h"
#include "ui/window.h"

#include "extapps/diskmgr/diskcopy.h"
#include "extapps/diskmgr/scandisk.h"

enum { P_DISKS, P_FORMAT, P_COPY, P_SCAN };
enum { R_DISK = 1, R_PART, R_FDD, R_NONE };
#define ROW(kind, unit, part) ((uint32_t)(kind) << 16 | (unit) << 8 | (part))
#define ROW_KIND(d) ((int)((d) >> 16))
#define ROW_UNIT(d) ((uint8_t)((d) >> 8))
#define ROW_PART(d) ((int)((d) & 0xFF))

#define MAX_ENDS (2 + ATA_MAX_DISKS + 1)
#define MAX_PARTS 16
#define HD_ID 0x80

typedef struct {
    window *win;
    control *tabs;
    /* Disks */
    control *list, *bar, *info, *b_copy, *b_scan;
    fs_part_t part[MAX_PARTS];
    int nparts;
    uint8_t part_unit;
    uint32_t rev;
    /* Copy Disk */
    control *from, *to, *verify, *cbar, *cmsg, *cgo;
    dc_end_t ends[MAX_ENDS];
    int nends;
    char src_img[FS_PATH_SZ], dst_img[FS_PATH_SZ];
    diskcopy_t dc;
    bool copying, asking;
    /* ScanDisk */
    control *vol, *surface, *sgo, *sbar, *issues, *smsg, *sfix;
    uint8_t vols[DRIVE_COUNT];
    int nvols;
    scandisk_t sd;
    bool checking, checked, fixed;

    control *fdrive, *fsize, *flabel, *fquick, *fgo, *fbar, *fmsg, *b_fmt;
    int sizes[FDD_MAX_FORMATS], nsizes;
    uint8_t ids[2 + ATA_MAX_DISKS];
    int nids;
    bool formatting;
    fdformat_t f;
} dm_t;

dm_t *me(control *c);
bool busy(dm_t *s);
void refresh(dm_t *s);
int home_unit(void);
void size_text(uint32_t sectors, char *out, int sz);

void format_page(dm_t *s, window *w, control *(*on)(control *, dm_t *, int));
void format_fill(dm_t *s);
void format_enable(dm_t *s);
void format_frame(dm_t *s);
void format_pick(dm_t *s, uint8_t id);

#endif
