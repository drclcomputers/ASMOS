// Copyright (c) 2026 @drclcomputers. All rights reserved.
//
// This work is licensed under the terms of the MIT license.
// For a copy, see <https://opensource.org/licenses/MIT>.

#ifndef DISKMGR_SCANDISK_H
#define DISKMGR_SCANDISK_H

/*
 * ScanDisk: checks a FAT12/16 volume, and (only when asked) fixes it.
 *
 * The check only reads: the FAT copies against each other, every file's
 * and folder's chain of clusters (each cluster in range, used, belonging
 * to one file only; as many as its size needs), the clusters no file has
 * (lost), and (the surface scan) that every cluster can be read. While it
 * runs, nothing else may write to the volume.
 *
 * Fixing, in an order that a power cut at any point leaves the volume no
 * worse than lost clusters (which the next check finds):
 *  - cross-linked files: the later one gets its own copies of the shared
 *    clusters, then its chain is pointed at them;
 *  - a broken chain (a link out of range, to a free cluster, or a loop):
 *    cut after the last good cluster; the file's size made to fit;
 *  - a size its clusters don't match: the size made to fit, or the
 *    clusters past it freed;
 *  - lost clusters: saved as FILE0000.CHK... in the root (or freed);
 *  - unreadable free clusters: marked bad, so nothing uses them;
 *  - last, FAT copies that disagree: the first copied over the others.
 * Unreadable clusters in a file are reported; their data is gone.
 */

#include "fs/fs.h"
#include "lib/core.h"

enum {
    SD_FAT_COPIES, /* the FAT copies are not the same */
    SD_BAD_CHAIN,  /* a link out of range, to a free or bad cluster */
    SD_LOOP,       /* the chain comes back on itself */
    SD_CROSS,      /* shares clusters with another file */
    SD_SIZE_BIG,   /* bigger than its clusters */
    SD_SIZE_SMALL, /* more clusters than its size needs */
    SD_LOST,       /* clusters in use that no file has */
    SD_UNREADABLE, /* a cluster that can't be read */
    SD_KINDS
};

typedef struct {
    uint8_t kind;
    bool dir;           /* (a folder's chain) */
    bool in_use;        /* SD_UNREADABLE: a file has it */
    char path[48];      /* the file or folder ("" for the volume) */
    uint32_t ent_lba;   /* its directory entry: the sector, */
    uint16_t ent_index; /* and the entry in it */
    uint16_t first;     /* its first cluster */
    uint32_t size;
    uint16_t at;    /* the cluster the problem is at */
    uint16_t prev;  /* the one before it in the chain */
    uint32_t count; /* clusters */
} sd_issue_t;

#define SD_MAX_ISSUES 96
#define SD_DEPTH 24

typedef struct {
    uint16_t cluster; /* 0: the root */
    uint16_t cur;     /* the cluster being read */
    uint32_t sector;
    uint32_t left; /* its good clusters still to read */
    uint16_t idx;  /* the entry in the sector to look at next */
    char path[48];
} sd_dir_t;

typedef struct {
    uint8_t drive;
    bool surface;
    /* results */
    sd_issue_t issue[SD_MAX_ISSUES];
    int nissues, more;
    uint32_t files, dirs, used_clusters, lost_clusters, bad_clusters;

    int phase;
    uint32_t pos;
    uint8_t *owned, *cur, *aux; /* bitmaps: a file has it; this chain (then:
                                 * lost); pointed at by a lost one */
    uint8_t *buf;               /* a cluster (the surface scan) */
    sd_dir_t stack[SD_DEPTH];
    int depth;
    const char *err;
} scandisk_t;

/* the check */
const char *sd_begin(scandisk_t *s, uint8_t drive, bool surface);
int sd_step(scandisk_t *s);
void sd_end(scandisk_t *s); /* (frees;  fix what the check found (synchronous).
                               save_lost: as FILE0000.CHK, else freed. */
const char *sd_fix(scandisk_t *s, bool save_lost);
void sd_describe(const sd_issue_t *i, char *out, int sz);

#endif
