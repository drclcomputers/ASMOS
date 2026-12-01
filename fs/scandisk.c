// Copyright (c) 2026 @drclcomputers. All rights reserved.
//
// This work is licensed under the terms of the MIT license.
// For a copy, see <https://opensource.org/licenses/MIT>.

#include "fs/scandisk.h"
#include "drivers/fdd.h"
#include "fs/fat_io.h"
#include "lib/alloc.h"
#include "lib/memory.h"
#include "lib/string.h"

enum { PH_FATS, PH_WALK, PH_LOST, PH_SURFACE, PH_DONE };

#define LOST_SLICE 2048
#define SURFACE_SLICE 8

static fat_vol_t *V(const scandisk_t *s) { return &g_drives[s->drive]; }
static uint32_t end_of(const scandisk_t *s) { return V(s)->cluster_count + 2; }
static uint32_t csize(const scandisk_t *s) {
    return (uint32_t)V(s)->bpb.sectors_per_cluster * 512;
}
static uint32_t needed(const scandisk_t *s, uint32_t size) {
    return (size + csize(s) - 1) / csize(s);
}

static bool bit(const uint8_t *m, uint32_t c) {
    return m[c >> 3] >> (c & 7) & 1;
}
static void set(uint8_t *m, uint32_t c) {
    m[c >> 3] |= (uint8_t)(1 << (c & 7));
}
static void clr(uint8_t *m, uint32_t c) {
    m[c >> 3] &= (uint8_t)~(1 << (c & 7));
}

static bool in_range(const scandisk_t *s, uint32_t c) {
    return c >= 2 && c < end_of(s);
}

static bool is_end(uint16_t v) { return v >= FAT16_RESERVED && v != FAT16_BAD; }

static sd_issue_t *add(scandisk_t *s, uint8_t kind) {
    if (s->nissues >= SD_MAX_ISSUES) {
        s->more++;
        return NULL;
    }
    sd_issue_t *i = &s->issue[s->nissues++];
    memset(i, 0, sizeof(*i));
    i->kind = kind;
    return i;
}

static void release(scandisk_t *s) {
    kfree(s->owned);
    kfree(s->cur);
    kfree(s->aux);
    kfree(s->buf);
    s->owned = s->cur = s->aux = s->buf = NULL;
    fs_volume_readonly(DRIVE_COUNT);
}

const char *sd_begin(scandisk_t *s, uint8_t drive, bool surface) {
    memset(s, 0, sizeof(*s));
    s->drive = drive;
    s->surface = surface;
    if (drive >= DRIVE_COUNT || !fs_drive_mounted(drive) ||
        (drive != DRIVE_FDD0 && drive != DRIVE_FDD1 && !fs_is_hd(drive)))
        return "ScanDisk checks FAT hard disk volumes and floppies.";
    fat_vol_t *v = V(s);
    if (v->fat_type != FAT_TYPE_FAT12 && v->fat_type != FAT_TYPE_FAT16)
        return "Not a FAT12 or FAT16 volume.";
    if (v->bpb.sectors_per_cluster == 0 || v->cluster_count == 0)
        return "The volume's boot sector is damaged.";
    uint32_t bytes = (end_of(s) + 7) / 8;
    s->owned = kmalloc(bytes);
    s->cur = kmalloc(bytes);
    s->aux = kmalloc(bytes);
    s->buf = kmalloc(csize(s));
    if (!s->owned || !s->cur || !s->aux || !s->buf) {
        release(s);
        return "Not enough memory to check this volume.";
    }
    memset(s->owned, 0, bytes);
    memset(s->cur, 0, bytes);
    memset(s->aux, 0, bytes);
    fat_cache_drop(drive);
    fs_volume_readonly(drive);
    s->phase = PH_FATS;
    return NULL;
}

void sd_end(scandisk_t *s) { release(s); }

// the check

/* the FAT copies: sector by sector against the first */
static bool step_fats(scandisk_t *s) {
    fat_vol_t *v = V(s);
    if (v->bpb.fat_count < 2 || s->pos >= v->bpb.sectors_per_fat)
        return true;
    uint8_t a[512], b[512];
    for (int k = 0; k < 8 && s->pos < v->bpb.sectors_per_fat; k++, s->pos++) {
        if (!fs_read_sector(s->drive, v->fat_lba + s->pos, a))
            continue;
        for (int c = 1; c < v->bpb.fat_count; c++) {
            uint32_t lba = v->fat_lba + c * v->bpb.sectors_per_fat + s->pos;
            if (!fs_read_sector(s->drive, lba, b) || memcmp(a, b, 512) != 0) {
                add(s, SD_FAT_COPIES);
                return true;
            }
        }
    }
    return s->pos >= v->bpb.sectors_per_fat;
}

static uint32_t check_chain(scandisk_t *s, const char *path, uint32_t lba,
                            uint16_t index, const dir_entry_t *e, bool dir) {
    uint16_t first = e->cluster_lo;
    uint32_t size = dir ? 0 : e->file_size;
    sd_issue_t base = {0};
    strncpy(base.path, path, sizeof(base.path) - 1);
    base.dir = dir;
    base.ent_lba = lba;
    base.ent_index = index;
    base.first = first;
    base.size = size;

    if (first == 0) {
        if (size > 0) {
            sd_issue_t *i = add(s, SD_SIZE_BIG);
            if (i)
                *i = base, i->kind = SD_SIZE_BIG;
        }
        return 0;
    }

    uint32_t n = 0, good = 0;
    uint16_t c = first, prev = 0;
    int kind = -1;
    bool shared = false;
    uint16_t at = 0, at_prev = 0;
    while (1) {
        if (!in_range(s, c)) {
            kind = SD_BAD_CHAIN, at = c, at_prev = prev;
            break;
        }
        if (bit(s->cur, c)) {
            kind = SD_LOOP, at = c, at_prev = prev;
            break;
        }
        uint16_t next = fat_get(s->drive, c);
        if (next == FAT16_FREE || next == FAT16_BAD) {
            kind = SD_BAD_CHAIN, at = c, at_prev = prev;
            break;
        }
        if (!shared && bit(s->owned, c)) {
            shared = true;
            at = c, at_prev = prev;
        }
        set(s->cur, c);
        if (!shared) {
            set(s->owned, c);
            good++;
        }
        n++;
        if (is_end(next))
            break;
        prev = c;
        c = next;
    }

    c = first;
    for (uint32_t k = 0; k < n && in_range(s, c); k++) {
        clr(s->cur, c);
        c = fat_get(s->drive, c);
    }
    s->used_clusters += good;

    if (kind >= 0) {
        sd_issue_t *i = add(s, (uint8_t)kind);
        if (i) {
            *i = base;
            i->kind = (uint8_t)kind;
            i->at = at;
            i->prev = at_prev;
            i->count = good;
        }
        return good;
    }
    if (shared) {
        sd_issue_t *i = add(s, SD_CROSS);
        if (i) {
            *i = base;
            i->kind = SD_CROSS;
            i->at = at;
            i->prev = at_prev;
            i->count = good;
        }
    }
    if (!dir) {
        uint32_t want = needed(s, size);
        int k = n < want                ? SD_SIZE_BIG
                : (n > want && !shared) ? SD_SIZE_SMALL
                                        : -1;
        if (k >= 0) {
            sd_issue_t *i = add(s, (uint8_t)k);
            if (i) {
                *i = base;
                i->kind = (uint8_t)k;
                i->count = n;
            }
        }
    }
    return good;
}

static void entry_name(const dir_entry_t *e, char *out) {
    int k = 0;
    for (int i = 0; i < 8 && e->name[i] != ' '; i++)
        out[k++] = (char)(i == 0 && e->name[0] == 0x05 ? 0xE5 : e->name[i]);
    if (e->ext[0] != ' ') {
        out[k++] = '.';
        for (int i = 0; i < 3 && e->ext[i] != ' '; i++)
            out[k++] = (char)e->ext[i];
    }
    out[k] = 0;
}

static void push(scandisk_t *s, uint16_t cluster, uint32_t clusters,
                 const char *path) {
    sd_dir_t *d = &s->stack[s->depth++];
    memset(d, 0, sizeof(*d));
    d->cluster = d->cur = cluster;
    d->left = clusters;
    strncpy(d->path, path, sizeof(d->path) - 1);
}

/* one sector of the folder on top of the stack */
static bool step_walk(scandisk_t *s) {
    if (s->depth == 0)
        return true;
    fat_vol_t *v = V(s);
    sd_dir_t *d = &s->stack[s->depth - 1];
    uint32_t lba;
    if (d->cluster == 0) {
        uint32_t sectors = (v->bpb.root_entry_count * 32u + 511) / 512;
        if (d->sector >= sectors) {
            s->depth--;
            return s->depth == 0;
        }
        lba = v->root_lba + d->sector;
    } else {
        if (d->sector >= v->bpb.sectors_per_cluster) {
            d->sector = 0;
            d->left--;
            d->cur = d->left ? fat_get(s->drive, d->cur) : 0;
        }
        if (d->left == 0 || !in_range(s, d->cur)) {
            s->depth--;
            return s->depth == 0;
        }
        lba = fat_cluster_to_lba(s->drive, d->cur) + d->sector;
    }

    dir_entry_t e[16];
    if (!fs_read_sector(s->drive, lba, e)) {
        d->sector++, d->idx = 0;
        return false;
    }
    for (; d->idx < 16; d->idx++) {
        const dir_entry_t *x = &e[d->idx];
        if (x->name[0] == DIR_ENTRY_END) {
            s->depth--;
            return s->depth == 0;
        }
        if (x->name[0] == DIR_ENTRY_FREE || (x->attr & 0x3F) == 0x0F ||
            (x->attr & ATTR_VOLUME_ID))
            continue;
        if (x->name[0] == '.')
            continue;
        char name[13], path[48];
        entry_name(x, name);
        snprintf(path, sizeof(path), "%s/%s", d->path, name);
        bool dir = (x->attr & ATTR_DIRECTORY) != 0;
        uint32_t good = check_chain(s, path, lba, d->idx, x, dir);
        if (!dir) {
            s->files++;
            continue;
        }
        s->dirs++;
        if (good && s->depth < SD_DEPTH) {
            d->idx++;
            push(s, x->cluster_lo, good, path);
            return false;
        }
    }
    d->sector++, d->idx = 0;
    return false;
}

/* clusters in use that no file has */
static bool step_lost(scandisk_t *s) {
    uint32_t end = end_of(s), n = 0;
    if (s->pos < end) {
        if (s->pos < 2)
            s->pos = 2;
        for (; s->pos < end && n < LOST_SLICE; s->pos++, n++) {
            uint16_t v = fat_get(s->drive, (uint16_t)s->pos);
            if (v == FAT16_FREE || v == FAT16_BAD || bit(s->owned, s->pos))
                continue;
            set(s->cur, s->pos);
            if (in_range(s, v))
                set(s->aux, v);
        }
        return false;
    }

    while (n < LOST_SLICE && s->pos < 3 * end) {
        uint32_t c = (s->pos - end) % end;
        bool loops = s->pos >= 2 * end;
        s->pos++, n++;
        if (c < 2 || !bit(s->cur, c) || (!loops && bit(s->aux, c)))
            continue;
        sd_issue_t *i = add(s, SD_LOST);
        uint32_t count = 0;
        uint16_t x = (uint16_t)c;
        while (in_range(s, x) && bit(s->cur, x)) {
            clr(s->cur, x);
            count++;
            x = fat_get(s->drive, x);
        }
        if (i) {
            i->at = (uint16_t)c;
            i->count = count;
        }
        s->lost_clusters += count;
    }
    return s->pos >= 3 * end;
}

static bool step_surface(scandisk_t *s) {
    if (!s->surface)
        return true;
    uint32_t end = end_of(s);
    if (s->pos < 2)
        s->pos = 2;
    uint8_t spc = V(s)->bpb.sectors_per_cluster;
    for (int n = 0; n < SURFACE_SLICE && s->pos < end; n++, s->pos++) {
        uint16_t c = (uint16_t)s->pos;
        uint16_t v = fat_get(s->drive, c);
        if (v == FAT16_BAD)
            continue;
        if (fs_read_sectors(s->drive, fat_cluster_to_lba(s->drive, c), spc,
                            s->buf))
            continue;
        s->bad_clusters++;
        sd_issue_t *i = add(s, SD_UNREADABLE);
        if (i) {
            i->at = c;
            i->in_use = v != FAT16_FREE;
        }
    }
    return s->pos >= end;
}

int sd_step(scandisk_t *s) {
    if (s->phase == PH_DONE)
        return 100;
    if (!s->owned) {
        s->err = "The check was stopped.";
        return -1;
    }
    bool next = false;
    switch (s->phase) {
    case PH_FATS:
        next = step_fats(s);
        break;
    case PH_WALK:
        next = step_walk(s);
        break;
    case PH_LOST:
        next = step_lost(s);
        break;
    case PH_SURFACE:
        next = step_surface(s);
        break;
    }
    if (next) {
        s->phase++;
        s->pos = 0;
        if (s->phase == PH_WALK)
            push(s, 0, 0, g_drive_paths[s->drive]);
        if (s->phase == PH_DONE) {
            fs_volume_readonly(DRIVE_COUNT);
            return 100;
        }
    }

    uint32_t end = end_of(s);
    int span = s->surface ? 35 : 0;
    switch (s->phase) {
    case PH_FATS:
        return 0;
    case PH_WALK:
        return 5 + (int)(s->used_clusters * 45 / end);
    case PH_LOST:
        return 50 + (int)(s->pos * 5 / end);
    default:
        return 65 + (int)(s->pos * (uint32_t)span / end);
    }
}

// fixing
static bool get_entry(const scandisk_t *s, const sd_issue_t *i, uint8_t *sec,
                      dir_entry_t **e) {
    if (!fs_read_sector(s->drive, i->ent_lba, sec))
        return false;
    *e = (dir_entry_t *)sec + i->ent_index;
    return (*e)->cluster_lo == i->first || i->first == 0;
}

/* the chain's nth cluster */
static uint16_t nth(const scandisk_t *s, uint16_t first, uint32_t n) {
    uint16_t c = first;
    for (uint32_t k = 1; k < n && in_range(s, c); k++)
        c = fat_get(s->drive, c);
    return c;
}

static bool fix_cut(scandisk_t *s, const sd_issue_t *i) {
    uint8_t sec[512];
    dir_entry_t *e;
    if (!get_entry(s, i, sec, &e))
        return false;
    if (i->count == 0) {
        e->cluster_lo = 0;
    } else if (!fat_set(s->drive, nth(s, i->first, i->count), FAT16_EOC)) {
        return false;
    }
    if (!i->dir && e->file_size > i->count * csize(s))
        e->file_size = i->count * csize(s);
    return fs_write_sector(s->drive, i->ent_lba, sec);
}

static bool fix_cross(scandisk_t *s, const sd_issue_t *i, const char **why) {
    uint8_t sec[512];
    dir_entry_t *e;
    if (!get_entry(s, i, sec, &e))
        return false;
    uint32_t want = i->dir ? 0 : needed(s, e->file_size);
    want = want > i->count ? want - i->count : 0;

    uint16_t head = 0, tail = 0, src = i->at;
    uint32_t copied = 0;
    uint8_t spc = V(s)->bpb.sectors_per_cluster;
    while (copied < want && in_range(s, src)) {
        uint16_t c = fat_alloc(s->drive);
        if (c == 0) {
            if (head)
                fat_free_chain(s->drive, head);
            *why = "Not enough free space to copy cross-linked files apart.";
            return false;
        }
        for (uint8_t k = 0; k < spc; k++) {
            uint8_t b[512];
            if (!fs_read_sector(s->drive, fat_cluster_to_lba(s->drive, src) + k,
                                b))
                memset(b, 0, 512);
            if (!fs_write_sector(s->drive, fat_cluster_to_lba(s->drive, c) + k,
                                 b)) {
                fat_set(s->drive, c, FAT16_FREE);
                if (head)
                    fat_free_chain(s->drive, head);
                return false;
            }
        }
        if (tail)
            fat_set(s->drive, tail, c);
        else
            head = c;
        tail = c;
        copied++;
        uint16_t next = fat_get(s->drive, src);
        if (is_end(next))
            break;
        src = next;
    }

    if (i->prev) {
        if (!fat_set(s->drive, i->prev, head ? head : FAT16_EOC))
            return false;
    } else {
        e->cluster_lo = head;
    }
    if (!i->dir && e->file_size > (i->count + copied) * csize(s))
        e->file_size = (i->count + copied) * csize(s);
    return fs_write_sector(s->drive, i->ent_lba, sec);
}

/* the size against the clusters */
static bool fix_size(scandisk_t *s, const sd_issue_t *i) {
    uint8_t sec[512];
    dir_entry_t *e;
    if (!get_entry(s, i, sec, &e))
        return false;
    uint32_t n = 0;
    uint16_t c = e->cluster_lo;
    while (in_range(s, c) && n < V(s)->cluster_count) {
        n++;
        uint16_t v = fat_get(s->drive, c);
        if (is_end(v) || v == FAT16_FREE || v == FAT16_BAD)
            break;
        c = v;
    }
    uint32_t want = needed(s, e->file_size);
    if (n < want) {
        e->file_size = n * csize(s);
        return fs_write_sector(s->drive, i->ent_lba, sec);
    }
    if (n == want || i->kind != SD_SIZE_SMALL)
        return true;

    uint16_t first = e->cluster_lo;
    uint16_t rest;
    if (want == 0) {
        e->cluster_lo = 0;
        if (!fs_write_sector(s->drive, i->ent_lba, sec))
            return false;
        rest = first;
    } else {
        uint16_t last = nth(s, first, want);
        rest = fat_get(s->drive, last);
        if (!fat_set(s->drive, last, FAT16_EOC))
            return false;
    }
    for (uint32_t k = want; k < n && in_range(s, rest); k++) {
        uint16_t next = fat_get(s->drive, rest);
        fat_set(s->drive, rest, FAT16_FREE);
        rest = next;
    }
    return true;
}

/* a lost chain: ended where the check found its end, then kept as
 * FILE0000.CHK (or freed) */
static bool fix_lost(scandisk_t *s, const sd_issue_t *i, bool save, int *serial,
                     const char **why) {
    uint16_t last = nth(s, i->at, i->count);
    if (!in_range(s, last))
        return false;
    if (!is_end(fat_get(s->drive, last)) && !fat_set(s->drive, last, FAT16_EOC))
        return false;
    if (!save) {
        uint16_t c = i->at;
        for (uint32_t k = 0; k < i->count && in_range(s, c); k++) {
            uint16_t next = fat_get(s->drive, c);
            fat_set(s->drive, c, FAT16_FREE);
            c = next;
        }
        return true;
    }
    char path[32];
    fat_file_t f;
    for (; *serial < 10000; (*serial)++) {
        snprintf(path, sizeof(path), "%s/FILE%04d.CHK", g_drive_paths[s->drive],
                 *serial);
        if (fs_open(path, &f)) {
            fs_close(&f);
            continue;
        }
        break;
    }
    if (*serial >= 10000 || !fs_create(path, &f)) {
        *why = "The root folder is full: lost clusters were left as they are.";
        return false;
    }
    (*serial)++;
    uint32_t lba = f.dir_entry_lba;
    int idx = f.dir_entry_idx;
    fs_close(&f);
    uint8_t sec[512];
    if (!fs_read_sector(s->drive, lba, sec))
        return false;
    dir_entry_t *e = (dir_entry_t *)sec + idx;
    uint16_t made = e->cluster_lo;
    e->cluster_lo = i->at;
    e->file_size = i->count * csize(s);
    if (!fs_write_sector(s->drive, lba, sec))
        return false;
    if (in_range(s, made) && made != i->at)
        fat_free_chain(s->drive, made);
    return true;
}

/* the first FAT over the others */
static bool fix_fats(scandisk_t *s) {
    fat_vol_t *v = V(s);
    uint8_t b[512];
    for (uint32_t k = 0; k < v->bpb.sectors_per_fat; k++) {
        if (!fs_read_sector(s->drive, v->fat_lba + k, b))
            return false;
        for (int c = 1; c < v->bpb.fat_count; c++)
            if (!fs_write_sector(
                    s->drive, v->fat_lba + c * v->bpb.sectors_per_fat + k, b))
                return false;
    }
    return true;
}

const char *sd_fix(scandisk_t *s, bool save_lost) {
    const char *why = NULL;
    bool failed = false;
    fs_volume_readonly(DRIVE_COUNT);
    fat_cache_drop(s->drive);
    static const uint8_t order[] = {SD_BAD_CHAIN,  SD_LOOP,       SD_CROSS,
                                    SD_SIZE_BIG,   SD_SIZE_SMALL, SD_LOST,
                                    SD_UNREADABLE, SD_FAT_COPIES};
    int serial = 0;
    for (unsigned o = 0; o < sizeof(order); o++)
        for (int k = 0; k < s->nissues; k++) {
            const sd_issue_t *i = &s->issue[k];
            if (i->kind != order[o])
                continue;
            bool ok = true;
            switch (i->kind) {
            case SD_BAD_CHAIN:
            case SD_LOOP:
                ok = fix_cut(s, i);
                break;
            case SD_CROSS:
                ok = fix_cross(s, i, &why);
                break;
            case SD_SIZE_BIG:
            case SD_SIZE_SMALL:
                ok = fix_size(s, i);
                break;
            case SD_LOST:
                ok = fix_lost(s, i, save_lost, &serial, &why);
                break;
            case SD_UNREADABLE:
                if (!i->in_use && fat_get(s->drive, i->at) == FAT16_FREE)
                    ok = fat_set(s->drive, i->at, FAT16_BAD);
                break;
            case SD_FAT_COPIES:
                ok = fix_fats(s);
                break;
            }
            failed = failed || !ok;
        }
    if (s->drive == DRIVE_FDD0 || s->drive == DRIVE_FDD1)
        failed = !fdd_flush(s->drive == DRIVE_FDD0 ? 0 : 1) || failed;
    fat_cache_drop(s->drive);
    fs_usage_invalidate(s->drive);
    g_fs_rev++;
    if (why)
        return why;
    if (failed)
        return "Some problems could not be fixed: a sector could not be "
               "written.";
    if (s->more)
        return "There were more problems than one pass fixes: check again.";
    return NULL;
}

void sd_describe(const sd_issue_t *i, char *out, int sz) {
    switch (i->kind) {
    case SD_FAT_COPIES:
        snprintf(out, sz, "The FAT copies differ");
        break;
    case SD_BAD_CHAIN:
        snprintf(out, sz, "Broken chain: %s", i->path);
        break;
    case SD_LOOP:
        snprintf(out, sz, "Chain loops: %s", i->path);
        break;
    case SD_CROSS:
        snprintf(out, sz, "Cross-linked: %s", i->path);
        break;
    case SD_SIZE_BIG:
        snprintf(out, sz, "Size too big: %s", i->path);
        break;
    case SD_SIZE_SMALL:
        snprintf(out, sz, "Clusters past end: %s", i->path);
        break;
    case SD_LOST:
        snprintf(out, sz, "Lost: %u cluster%s at %u", (unsigned)i->count,
                 i->count == 1 ? "" : "s", (unsigned)i->at);
        break;
    case SD_UNREADABLE:
        snprintf(out, sz, "Unreadable cluster %u (%s)", (unsigned)i->at,
                 i->in_use ? "in a file" : "free");
        break;
    default:
        snprintf(out, sz, "?");
    }
}
