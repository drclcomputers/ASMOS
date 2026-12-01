// Copyright (c) 2026 @drclcomputers. All rights reserved.
//
// This work is licensed under the terms of the MIT license.
// For a copy, see <https://opensource.org/licenses/MIT>.

/* (in the kernel's tests: the kernel's own; in the app: through
 * extapps/shim_sys) */
#ifdef EXT_APP
#include "extapps/shim_sys.h"
#endif
#include "extapps/diskmgr/diskcopy.h"

#include "config/runtime_config.h"
#include "drivers/ata.h"
#include "drivers/fdd.h"
#include "lib/alloc.h"
#include "lib/memory.h"
#include "lib/string.h"
#include "os/os.h"

#define HD_SLICE 64

// the two ends
void dc_end_name(const dc_end_t *e, char *out, int sz) {
    if (e->kind == DC_FLOPPY)
        snprintf(out, (size_t)sz, "FDD%u", (unsigned)e->unit);
    else if (e->kind == DC_DISK)
        snprintf(out, (size_t)sz, "Disk %u", (unsigned)e->unit + 1);
    else {
        const char *slash = strrchr(e->path, '/');
        snprintf(out, (size_t)sz, "%s", slash ? slash + 1 : e->path);
    }
}

/* the floppy size of n sectors */
static int media_of(uint32_t n) {
    for (int m = 1; m < FDD_MEDIA_COUNT; m++) {
        const fdd_format_t *f = &FDD_FORMATS[m];
        if ((uint32_t)f->spt * f->heads * f->tracks == n)
            return m;
    }
    return 0;
}

static bool drive_can(uint8_t unit, int media) {
    int fm[FDD_MAX_FORMATS], n = fdd_drive_formats(unit, fm);
    for (int i = 0; i < n; i++)
        if (fm[i] == media)
            return true;
    return false;
}

/* the volume a path is on, and its disk */
static int disk_of_path(const char *path, uint8_t *drive) {
    char dir[FS_PATH_SZ];
    strlcpy(dir, path, sizeof(dir));
    char *slash = strrchr(dir, '/');
    if (slash)
        *(slash == dir ? slash + 1 : slash) = 0;
    uint16_t cl;
    uint8_t d;
    if (!fs_resolve_dir(dir[0] ? dir : "/", &d, &cl))
        return -2;
    if (drive)
        *drive = d;
    return fs_is_hd(d) ? g_drives[d].unit : -1;
}

/* the disk ASMOS runs from */
static int home_disk(void) {
    uint8_t u;
    if (g_setup_mode || !fs_drive_mounted(DRIVE_HDA) ||
        !fs_hd_where(DRIVE_HDA, &u, NULL, NULL))
        return -1;
    return u;
}

static uint32_t track_left(const diskcopy_t *c, uint32_t lba, uint32_t max) {
    uint32_t spt = FDD_FORMATS[c->media].spt;
    uint32_t n = spt - lba % spt;
    return n < max ? n : max;
}

static void unlock(diskcopy_t *c) {
    (void)c;
    fs_disk_busy(-1, -1, 0);
}

static void release(diskcopy_t *c) {
    if (c->f_open) {
        fs_close(&c->f);
        c->f_open = false;
    }
    kfree(c->buf);
    kfree(c->chk);
    c->buf = c->chk = NULL;
}

static void settle(diskcopy_t *c) {
    unlock(c);
    if (c->dst.kind == DC_FLOPPY) {
        uint8_t d = c->dst.unit ? DRIVE_FDD1 : DRIVE_FDD0;
        fdd_flush(c->dst.unit);
        fdd_forget_media(c->dst.unit);
        fs_unmount(d);
        fs_mount_drive(d);
    }
    if (c->src.kind == DC_FLOPPY && c->src.unit != c->dst.unit) {
        uint8_t d = c->src.unit ? DRIVE_FDD1 : DRIVE_FDD0;
        fs_unmount(d);
        fs_mount_drive(d);
    }
    if (c->dst.kind == DC_DISK)
        fs_rescan_volumes();
}

static int fail(diskcopy_t *c, const char *why) {
    c->err = why;
    bool partial_image = c->dst.kind == DC_IMAGE && c->f_open;
    release(c);
    if (partial_image)
        fs_delete(c->dst.path);
    settle(c);
    c->phase = DC_FAILED;
    return -1;
}

const char *dc_begin(diskcopy_t *c) {
    c->phase = DC_FAILED;
    c->buf = c->chk = NULL;
    c->f_open = false;
    c->done = c->at = c->len = c->pos = 0;
    c->formatted = 0;
    c->media = 0;
    c->err = NULL;
    dc_end_t *s = &c->src, *d = &c->dst;
    if (s->kind == d->kind &&
        (s->kind == DC_IMAGE ? !strcasecmp(s->path, d->path)
                             : s->unit == d->unit) &&
        s->kind != DC_FLOPPY)
        return "the source and the destination are the same";

    /* how big is the source */
    if (s->kind == DC_FLOPPY) {
        if (s->unit > 1 || !fdd_is_present(s->unit))
            return "there is no such floppy drive";
        fdd_take_change(s->unit);
        fdd_forget_media(s->unit);
        c->media = fdd_detect(s->unit);
        if (c->media <= FDD_MEDIA_NONE)
            return "there is no disk in the source drive (or it can't be read)";
        c->total = fdd_total_sectors(s->unit);
    } else if (s->kind == DC_DISK) {
        const ata_disk_t *a = ata_unit(s->unit);
        if (!a)
            return "there is no such hard disk";
        c->total = a->sectors;
    } else {
        dir_entry_t de;
        if (!fs_find(s->path, &de) || (de.attr & ATTR_DIRECTORY))
            return "the image file isn't there";
        if (!de.file_size || de.file_size % 512)
            return "that isn't a disk image (its size isn't whole sectors)";
        c->total = de.file_size / 512;
    }

    /* checks whether it fits in the destination */
    int home = home_disk();
    if (d->kind == DC_FLOPPY) {
        if (d->unit > 1 || !fdd_is_present(d->unit))
            return "there is no such floppy drive";
        if (s->kind != DC_FLOPPY)
            c->media = media_of(c->total);
        if (!c->media)
            return "that is not the size of a floppy disk";
        if (!drive_can(d->unit, c->media))
            return "the destination drive can't hold a disk of that size";
    } else if (d->kind == DC_DISK) {
        const ata_disk_t *a = ata_unit(d->unit);
        if (!a)
            return "there is no such hard disk";
        if (d->unit == home)
            return "ASMOS runs from that disk: it can't be written over";
        if (a->sectors < c->total)
            return "the destination disk is smaller than the source";
    } else {
        uint8_t vol;
        int du = disk_of_path(d->path, &vol);
        if (du == -2)
            return "the image's folder isn't there";
        if (s->kind == DC_DISK && du == s->unit)
            return "the image can't go on the disk being copied";
        if (s->kind == DC_FLOPPY && !fs_is_hd(vol) &&
            vol == (s->unit ? DRIVE_FDD1 : DRIVE_FDD0))
            return "the image can't go on the floppy being copied";
        uint32_t tb, ub;
        if (fs_get_usage_drive(vol, &tb, &ub) && tb - ub < c->total * 512u)
            return "there isn't room for the image there";
    }
    if (s->kind == DC_IMAGE) {
        uint8_t vol;
        int su = disk_of_path(s->path, &vol);
        if (d->kind == DC_DISK && su == d->unit)
            return "the image is on the disk being written";
        if (d->kind == DC_FLOPPY && vol == (d->unit ? DRIVE_FDD1 : DRIVE_FDD0))
            return "the image is on the floppy being written";
    }

    /* the buffer: one drive for both, as much of the disk as memory holds */
    c->swaps =
        s->kind == DC_FLOPPY && d->kind == DC_FLOPPY && s->unit == d->unit;
    uint32_t cyl = c->media ? (uint32_t)FDD_FORMATS[c->media].spt *
                                  FDD_FORMATS[c->media].heads
                            : HD_SLICE;
    uint32_t want = c->swaps ? c->total : cyl > HD_SLICE ? cyl : HD_SLICE;
    if (c->media) /* whole cylinders */
        want = (want + cyl - 1) / cyl * cyl;
    for (; want >= cyl; want = want * 3 / 4 / cyl * cyl) {
        c->buf = kmalloc(want * 512);
        if (c->buf || want == cyl)
            break;
    }
    if (!c->buf)
        return "there isn't enough memory";
    c->cap = want;
    c->chk = kmalloc(cyl * 512);
    if (!c->chk) {
        release(c);
        return "there isn't enough memory";
    }

    /* the image file */
    if (s->kind == DC_IMAGE) {
        if (!fs_open(s->path, &c->f)) {
            release(c);
            return "the image can't be opened";
        }
        c->f_open = true;
    } else if (d->kind == DC_IMAGE) {
        dir_entry_t de;
        if (fs_find(d->path, &de))
            fs_delete(d->path);
        if (!fs_create(d->path, &c->f)) {
            release(c);
            return "the image file can't be made";
        }
        c->f_open = true;
    }

    uint8_t fl = 0;
    if (s->kind == DC_FLOPPY)
        fl |= (uint8_t)(1u << s->unit);
    if (d->kind == DC_FLOPPY)
        fl |= (uint8_t)(1u << d->unit);
    if (d->kind == DC_DISK)
        fs_unmount_unit(d->unit);
    fs_disk_busy(s->kind == DC_DISK ? s->unit : -1,
                 d->kind == DC_DISK ? d->unit : -1, fl);
    c->phase = DC_READ;
    c->len = c->total < c->cap ? c->total : c->cap;
    return NULL;
}

// the steps
static bool rd(diskcopy_t *c, const dc_end_t *e, uint32_t lba, uint32_t n,
               uint8_t *out) {
    if (e->kind == DC_FLOPPY) {
        for (uint32_t i = 0; i < n; i++)
            if (!fdd_read_sector(e->unit, lba + i, out + i * 512))
                return false;
        return true;
    }
    if (e->kind == DC_DISK)
        return ata_read_sectors(e->unit, lba, (uint8_t)n, out);
    return fs_read(&c->f, out, (int)(n * 512)) == (int)(n * 512);
}

static bool floppy_write(diskcopy_t *c, uint32_t lba, uint32_t n,
                         const uint8_t *from) {
    uint8_t u = c->dst.unit;
    for (int tries = 0; tries < 2; tries++) {
        bool ok = true;
        for (uint32_t i = 0; i < n && ok; i++)
            ok = fdd_write_sector(u, lba + i, from + i * 512);
        if (ok && fdd_flush(u))
            return true;
        if (tries || fdd_write_protected(u))
            break;
        const fdd_format_t *f = &FDD_FORMATS[c->media];
        uint32_t track = lba / f->spt;
        fdd_set_media(u, c->media);
        if (!fdd_format_track(u, (uint8_t)(track / f->heads),
                              (uint8_t)(track % f->heads)))
            break;
        c->formatted++;
    }
    return false;
}

static bool wr(diskcopy_t *c, uint32_t lba, uint32_t n, const uint8_t *from) {
    if (c->dst.kind == DC_FLOPPY)
        return floppy_write(c, lba, n, from);
    if (c->dst.kind == DC_DISK)
        return ata_write_sectors(c->dst.unit, lba, (uint8_t)n, from);
    return fs_write(&c->f, from, (int)(n * 512)) == (int)(n * 512);
}

static uint32_t slice(diskcopy_t *c, bool floppy, uint32_t lba) {
    uint32_t left = c->len - c->pos;
    if (floppy)
        return track_left(c, lba, left);
    return left < HD_SLICE ? left : HD_SLICE;
}

static int pct(const diskcopy_t *c) {
    uint32_t part = 0, steps = c->verify && c->dst.kind != DC_IMAGE ? 3 : 2;
    if (c->phase == DC_READ)
        part = c->pos;
    else if (c->phase == DC_WRITE || c->phase == DC_SWAP_DST)
        part = c->len + (c->phase == DC_WRITE ? c->pos : 0);
    else if (c->phase == DC_VERIFY)
        part = 2 * c->len + c->pos;
    uint32_t done = c->at * steps + part, all = c->total * steps;
    uint32_t p = done / (all / 100 + 1);
    return p > 99 ? 99 : (int)p;
}

static int next_piece(diskcopy_t *c) {
    c->at += c->len;
    c->done = c->at;
    c->pos = 0;
    if (c->at >= c->total) {
        if (c->dst.kind == DC_FLOPPY && !fdd_flush(c->dst.unit))
            return fail(c, "the destination disk can't be written");
        release(c);
        settle(c);
        c->phase = DC_DONE;
        return 100;
    }
    uint32_t left = c->total - c->at;
    c->len = left < c->cap ? left : c->cap;
    c->phase = c->swaps ? DC_SWAP_SRC : DC_READ;
    return pct(c);
}

int dc_step(diskcopy_t *c) {
    uint32_t lba = c->at + c->pos, n;
    switch (c->phase) {
    case DC_READ:
        n = slice(c, c->src.kind == DC_FLOPPY, lba);
        if (!rd(c, &c->src, lba, n, c->buf + c->pos * 512))
            return fail(c, c->src.kind == DC_IMAGE
                               ? "the image file can't be read"
                               : "the source can't be read (a bad disk?)");
        c->pos += n;
        if (c->pos >= c->len) {
            c->pos = 0;
            if (c->swaps)
                c->phase = DC_SWAP_DST;
            else {
                c->phase = DC_WRITE;
                if (c->dst.kind == DC_FLOPPY && c->at == 0)
                    fdd_set_media(c->dst.unit, c->media);
            }
        }
        return pct(c);
    case DC_WRITE:
        n = slice(c, c->dst.kind == DC_FLOPPY, lba);
        if (c->dst.kind == DC_FLOPPY && c->pos == 0 && c->at == 0 &&
            fdd_write_protected(c->dst.unit))
            return fail(c, "the destination disk is write-protected");
        if (!wr(c, lba, n, c->buf + c->pos * 512))
            return fail(c, c->dst.kind == DC_IMAGE
                               ? "the image file can't be written (full?)"
                               : "the destination can't be written");
        c->pos += n;
        if (c->pos >= c->len) {
            if (c->verify && c->dst.kind != DC_IMAGE) {
                c->pos = 0;
                c->phase = DC_VERIFY;
                if (c->dst.kind == DC_FLOPPY)
                    fdd_set_media(c->dst.unit, c->media);
                return pct(c);
            }
            return next_piece(c);
        }
        return pct(c);
    case DC_VERIFY:
        n = slice(c, c->dst.kind == DC_FLOPPY, lba);
        if (!rd(c, &c->dst, lba, n, c->chk) ||
            memcmp(c->chk, c->buf + c->pos * 512, n * 512))
            return fail(c, "what was written doesn't read back the same "
                           "(a bad disk?)");
        c->pos += n;
        if (c->pos >= c->len)
            return next_piece(c);
        return pct(c);
    case DC_DONE:
        return 100;
    case DC_FAILED:
        return -1;
    default:
        return pct(c);
    }
}

void dc_continue(diskcopy_t *c) {
    uint8_t u = c->src.unit;
    fdd_take_change(u);
    fdd_forget_media(u);
    if (c->phase == DC_SWAP_DST) {
        fdd_set_media(u, c->media);
        c->phase = DC_WRITE;
        c->pos = 0;
    } else if (c->phase == DC_SWAP_SRC) {
        if (fdd_detect(u) != c->media) {
            fail(c, "that isn't the source disk (another size, or none)");
            return;
        }
        c->phase = DC_READ;
        c->pos = 0;
    }
}

void dc_cancel(diskcopy_t *c) {
    if (c->phase != DC_DONE && c->phase != DC_FAILED)
        fail(c, "stopped");
}
