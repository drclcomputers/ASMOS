// Copyright (c) 2026 @drclcomputers. All rights reserved.
//
// This work is licensed under the terms of the MIT license.
// For a copy, see <https://opensource.org/licenses/MIT>.

/*
 * Disk Manager: the hard disks (up to four on the IDE cables), their
 * partitions and volumes (HDA..HDH), the floppy drives; Copy Disk (a
 * floppy, a whole hard disk or an image file, sector by sector) and
 * ScanDisk (a volume checked; fixed only when asked).
 */

#include "drivers/ata.h"
#include "drivers/fdd.h"
#include "fs/diskcopy.h"
#include "fs/fs.h"
#include "fs/scandisk.h"
#include "os/api.h"
#include "ui/desktop_fs.h"
#include "ui/uifont.h"

enum { P_DISKS, P_COPY, P_SCAN };
enum { R_DISK = 1, R_PART, R_FDD, R_NONE };
#define ROW(kind, unit, part) ((uint32_t)(kind) << 16 | (unit) << 8 | (part))
#define ROW_KIND(d) ((int)((d) >> 16))
#define ROW_UNIT(d) ((uint8_t)((d) >> 8))
#define ROW_PART(d) ((int)((d) & 0xFF))

#define MAX_ENDS (2 + ATA_MAX_DISKS + 1)
#define MAX_PARTS 16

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
} dm_t;

app_descriptor diskmgr_app;

static dm_t *me(control *c) { return c ? c->win->userdata : NULL; }
static bool busy(dm_t *s) { return s->copying || s->checking; }

static void size_text(uint32_t sectors, char *out, int sz) {
    if (sectors >= 20480)
        snprintf(out, sz, "%u MB", (unsigned)(sectors / 2048));
    else if (sectors >= 2048)
        snprintf(out, sz, "%u.%u MB", (unsigned)(sectors / 2048),
                 (unsigned)(sectors % 2048 * 10 / 2048));
    else
        snprintf(out, sz, "%u KB", (unsigned)(sectors / 2));
}

static int home_unit(void) {
    uint8_t u;
    if (g_setup_mode || !fs_drive_mounted(DRIVE_HDA) ||
        !fs_hd_where(DRIVE_HDA, &u, NULL, NULL))
        return -1;
    return u;
}

// Disks
static void part_row(dm_t *s, uint8_t u, const fs_part_t *p, int k) {
    char b[120], size[16], note[64] = "";
    size_text(p->sectors, size, sizeof size);
    const char *kind =
        p->type == PART_WHOLE ? "FAT (all)" : fs_part_type_name(p->type);
    char name[8] = "  --";
    if (p->drive < DRIVE_COUNT) {
        snprintf(name, sizeof name, "  %s", g_drive_paths[p->drive] + 1);
        uint32_t t, used;
        const char *l = fs_drive_label(p->drive);
        if (fs_get_usage_drive(p->drive, &t, &used)) {
            char fr[16];
            size_text((t - used) / 512, fr, sizeof fr);
            snprintf(note, sizeof note, "%s, %s free", l ? l : "", fr);
        } else
            snprintf(note, sizeof note, "%s", l ? l : "");
    } else if (fs_part_is_fat(p->type)) {
        strcpy(note, "not formatted");
    }
    if (p->logical)
        strncat(note, note[0] ? ", logical" : "logical",
                sizeof note - strlen(note) - 1);
    if (p->active)
        strncat(note, note[0] ? ", boot" : "boot",
                sizeof note - strlen(note) - 1);
    snprintf(b, sizeof b, "%s\t%s\t%s\t%s", name, kind, size, note);
    list_add_data(s->list, b, ROW(R_PART, u, k));
}

static void fill_disks(dm_t *s) {
    int sel = list_sel(s->list);
    list_clear(s->list);
    list_add(s->list, "Name\tKind\tSize\tNotes");
    int home = home_unit();
    for (int u = 0; u < ata_unit_count(); u++) {
        const ata_disk_t *a = ata_unit((uint8_t)u);
        if (!a)
            continue;
        char b[120], size[16];
        size_text(a->sectors, size, sizeof size);
        snprintf(b, sizeof b, "Disk %d\t%s\t%s\t%s", u + 1, ata_place_name(a),
                 size, u == home ? "ASMOS runs from it" : a->model);
        list_add_data(s->list, b, ROW(R_DISK, u, 0));
        fs_part_t p[MAX_PARTS];
        int np = fs_list_partitions((uint8_t)u, p, MAX_PARTS);
        if (np <= 0)
            list_add_data(s->list, "  (empty)\t\t\tno partitions",
                          ROW(R_NONE, u, 0));
        for (int k = 0; k < np; k++)
            part_row(s, (uint8_t)u, &p[k], k);
    }
    for (uint8_t f = 0; f < 2; f++) {
        if (!fdd_is_present(f))
            continue;
        uint8_t d = f ? DRIVE_FDD1 : DRIVE_FDD0;
        char b[120], size[16] = "";
        int kind = fdd_drive_kind(f);
        const char *note = "no disk";
        if (fs_drive_mounted(d)) {
            const bpb_t *p = &g_drives[d].bpb;
            size_text(p->total_sectors_16 ? p->total_sectors_16
                                          : p->total_sectors_32,
                      size, sizeof size);
            note = fs_drive_label(d);
        }
        snprintf(b, sizeof b, "FDD%u\t%s drive\t%s\t%s", f,
                 kind > 0 ? FDD_FORMATS[kind].name : "floppy", size, note);
        list_add_data(s->list, b, ROW(R_FDD, f, 0));
    }
    int n = list_count(s->list);
    list_set_sel(s->list, sel > 0 && sel < n ? sel : n > 1 ? 1 : -1);
    s->rev = g_fs_rev;
}

static void pick_row(dm_t *s) {
    int i = list_sel(s->list);
    uint32_t d = i > 0 ? list_data(s->list, i) : 0;
    int kind = ROW_KIND(d);
    char b[120] = "";
    s->nparts = 0;
    s->part_unit = 0xFF;
    if (kind == R_DISK || kind == R_PART || kind == R_NONE) {
        uint8_t u = ROW_UNIT(d);
        const ata_disk_t *a = ata_unit(u);
        int np = fs_list_partitions(u, s->part, MAX_PARTS);
        s->nparts = np > 0 ? np : 0;
        s->part_unit = u;
        if (kind == R_PART && ROW_PART(d) < s->nparts) {
            const fs_part_t *p = &s->part[ROW_PART(d)];
            snprintf(b, sizeof b, "Sectors %u to %u of disk %u%s",
                     (unsigned)p->lba, (unsigned)(p->lba + p->sectors - 1),
                     (unsigned)u + 1,
                     p->drive < DRIVE_COUNT ? "" : ": no volume");
        } else if (a) {
            snprintf(b, sizeof b, "%s, %u sectors%s", a->model,
                     (unsigned)a->sectors, a->lba ? "" : " (CHS)");
        }
    } else if (kind == R_FDD) {
        uint8_t f = ROW_UNIT(d);
        uint8_t dr = f ? DRIVE_FDD1 : DRIVE_FDD0;
        if (fs_drive_mounted(dr)) {
            uint32_t t, used;
            fs_get_usage_drive(dr, &t, &used);
            snprintf(b, sizeof b, "Floppy drive %u: %u KB free of %u KB", f,
                     (unsigned)((t - used) / 1024), (unsigned)(t / 1024));
        } else {
            snprintf(b, sizeof b, "Floppy drive %u: no disk (or not FAT)", f);
        }
    }
    ctl_set_text(s->info, b);
    bool vol = (kind == R_PART && ROW_PART(d) < s->nparts &&
                s->part[ROW_PART(d)].drive < DRIVE_COUNT) ||
               (kind == R_FDD &&
                fs_drive_mounted(ROW_UNIT(d) ? DRIVE_FDD1 : DRIVE_FDD0));
    ctl_enable(s->b_scan, vol && !busy(s));
    ctl_enable(s->b_copy, kind == R_DISK || kind == R_FDD || kind == R_NONE ||
                              kind == R_PART);
    wm_invalidate(s->win);
}

static void paint_bar(control *c, int x, int y, int w, int h) {
    dm_t *s = me(c);
    fill_rect(x, y, w, h, WHITE);
    if (!s || s->part_unit == 0xFF)
        return;
    const ata_disk_t *a = ata_unit(s->part_unit);
    if (!a || !a->sectors)
        return;
    int i = list_sel(s->list);
    uint32_t d = i > 0 ? list_data(s->list, i) : 0;
    int sel = ROW_KIND(d) == R_PART ? ROW_PART(d) : -1;
    uint32_t per = (a->sectors + (uint32_t)w - 1) / (uint32_t)w;
    for (int k = 0; k < s->nparts; k++) {
        const fs_part_t *p = &s->part[k];
        int x0 = x + (int)(p->lba / per);
        int x1 = x + (int)((p->lba + p->sectors) / per);
        if (x1 <= x0)
            x1 = x0 + 1;
        bool fat = p->drive < DRIVE_COUNT;
        fill_rect(x0, y, x1 - x0, h, fat ? BLUE : DARK_GRAY);
        draw_line(x1 - 1, y, x1 - 1, y + h - 1, WHITE);
        const char *t =
            fat ? g_drive_paths[p->drive] + 1 : fs_part_type_name(p->type);
        if (text_width(t, UI_FONT_SMALL) < x1 - x0 - 3)
            draw_string(x0 + 2, y + (h - 6) / 2, t, WHITE, UI_FONT_SMALL);
        if (k == sel)
            draw_rect(x0, y, x1 - x0, h, YELLOW);
    }
}

static void on_list(control *c, int ev) {
    if (ev == EV_CHANGE)
        pick_row(me(c));
}

// Copy Disk
static void end_label(const dm_t *s, int i, bool src, char *b, int sz) {
    const dc_end_t *e = &s->ends[i];
    if (e->kind == DC_IMAGE) {
        const char *p = src ? s->src_img : s->dst_img;
        const char *slash = strrchr(p, '/');
        snprintf(b, sz, p[0] ? "Image: %s" : "Image file...",
                 slash ? slash + 1 : p);
        return;
    }
    dc_end_name(e, b, sz);
}

static void fill_ends(dm_t *s) {
    int fs = ctl_value(s->from), ts = ctl_value(s->to);
    s->nends = 0;
    for (uint8_t f = 0; f < 2; f++)
        if (fdd_is_present(f)) {
            dc_end_t *e = &s->ends[s->nends++];
            memset(e, 0, sizeof(*e));
            e->kind = DC_FLOPPY;
            e->unit = f;
        }
    for (int u = 0; u < ata_unit_count() && s->nends < MAX_ENDS - 1; u++)
        if (ata_unit((uint8_t)u)) {
            dc_end_t *e = &s->ends[s->nends++];
            memset(e, 0, sizeof(*e));
            e->kind = DC_DISK;
            e->unit = (uint8_t)u;
        }
    dc_end_t *e = &s->ends[s->nends++];
    memset(e, 0, sizeof(*e));
    e->kind = DC_IMAGE;
    list_clear(s->from);
    list_clear(s->to);
    for (int i = 0; i < s->nends; i++) {
        char b[48];
        end_label(s, i, true, b, sizeof b);
        list_add(s->from, b);
        end_label(s, i, false, b, sizeof b);
        list_add(s->to, b);
    }
    list_set_sel(s->from, fs >= 0 && fs < s->nends ? fs : 0);
    list_set_sel(s->to, ts >= 0 && ts < s->nends ? ts : 0);
}

static void copy_enable(dm_t *s) {
    int t = ctl_value(s->to);
    bool img = t >= 0 && t < s->nends && s->ends[t].kind == DC_IMAGE;
    ctl_enable(s->from, !s->copying);
    ctl_enable(s->to, !s->copying);
    ctl_enable(s->verify, !s->copying && !img);
    if (img)
        ctl_set_value(s->verify, 0);
    ctl_enable(s->cgo, !s->checking);
    ctl_set_text(s->cgo, s->copying ? "Stop" : "Copy");
}

static void picked_src_img(void *user, const char *path) {
    dm_t *s = user;
    if (path)
        strncpy(s->src_img, path, FS_PATH_MAX);
    fill_ends(s);
    if (!path && !s->src_img[0])
        list_set_sel(s->from, 0);
    copy_enable(s);
}

static void picked_dst_img(void *user, const char *path) {
    dm_t *s = user;
    if (path)
        strncpy(s->dst_img, path, FS_PATH_MAX);
    fill_ends(s);
    if (!path && !s->dst_img[0])
        list_set_sel(s->to, 0);
    copy_enable(s);
}

static void on_end(control *c, int ev) {
    dm_t *s = me(c);
    if (ev != EV_CHANGE || !s)
        return;
    int i = ctl_value(c);
    if (i >= 0 && i < s->nends && s->ends[i].kind == DC_IMAGE) {
        if (c == s->from)
            dlg_open_file(s->win, "Copy From an Image", "/HDA", "IMG",
                          picked_src_img, s);
        else
            dlg_save_file(s->win, "Copy To an Image", "/HDA", "DISK.IMG", "IMG",
                          picked_dst_img, s);
    }
    copy_enable(s);
}

static bool get_ends(dm_t *s) {
    int f = ctl_value(s->from), t = ctl_value(s->to);
    if (f < 0 || t < 0 || f >= s->nends || t >= s->nends)
        return false;
    s->dc.src = s->ends[f];
    s->dc.dst = s->ends[t];
    if (s->dc.src.kind == DC_IMAGE)
        strcpy(s->dc.src.path, s->src_img);
    if (s->dc.dst.kind == DC_IMAGE)
        strcpy(s->dc.dst.path, s->dst_img);
    return !((s->dc.src.kind == DC_IMAGE && !s->src_img[0]) ||
             (s->dc.dst.kind == DC_IMAGE && !s->dst_img[0]));
}

static void copy_go(void *user, bool yes) {
    dm_t *s = user;
    if (!yes)
        return;
    s->dc.verify = ctl_value(s->verify) != 0 && s->dc.dst.kind != DC_IMAGE;
    const char *e = dc_begin(&s->dc);
    if (e) {
        char b[160];
        snprintf(b, sizeof b, "The disk can't be copied: %s.", e);
        dlg_message(s->win, "Copy Disk", b);
        return;
    }
    s->copying = true;
    s->asking = false;
    ctl_set_value(s->cbar, 0);
    ctl_set_text(s->cmsg, "Reading...");
    copy_enable(s);
}

static void copy_stopped(dm_t *s, const char *msg) {
    s->copying = false;
    s->asking = false;
    ctl_set_text(s->cmsg, msg);
    fill_ends(s);
    copy_enable(s);
    fill_disks(s);
    pick_row(s);
    desktop_fs_set_dirty();
}

static void on_copy(control *c, int ev) {
    dm_t *s = me(c);
    if (ev != EV_CLICK || !s)
        return;
    if (s->copying) {
        dc_cancel(&s->dc);
        copy_stopped(s, "Stopped. The destination is only partly written.");
        return;
    }
    if (!get_ends(s)) {
        dlg_message(s->win, "Copy Disk", "Pick the image file first.");
        return;
    }
    char from[48], to[48], q[240];
    dc_end_name(&s->dc.src, from, sizeof from);
    dc_end_name(&s->dc.dst, to, sizeof to);
    if (s->dc.dst.kind == DC_IMAGE) {
        snprintf(q, sizeof q, "Copy every sector of %s into the image %s?",
                 from, to);
    } else if (s->dc.src.kind == DC_FLOPPY && s->dc.dst.kind == DC_FLOPPY &&
               s->dc.src.unit == s->dc.dst.unit) {
        snprintf(q, sizeof q,
                 "Copy the disk in %s to another disk, in the same drive?\n\n"
                 "You will be asked to change disks. Everything on the "
                 "destination disk will be replaced.",
                 from);
    } else {
        snprintf(q, sizeof q,
                 "Copy %s to %s?\n\nEverything on %s will be replaced: "
                 "every partition, every file.",
                 from, to, to);
    }
    dlg_confirm(s->win, "Copy Disk", q, copy_go, s);
}

static void swapped(void *user, int choice) {
    dm_t *s = user;
    s->asking = false;
    if (!s->copying)
        return;
    if (choice != 0) {
        dc_cancel(&s->dc);
        copy_stopped(s, "Stopped.");
        return;
    }
    dc_continue(&s->dc);
}

static void copy_frame(dm_t *s) {
    if (s->asking)
        return;
    int p = dc_step(&s->dc);
    if (p < 0) {
        char b[160];
        snprintf(b, sizeof b, "Failed: %s.", s->dc.err ? s->dc.err : "?");
        copy_stopped(s, "Failed.");
        dlg_message(s->win, "Copy Disk", b);
        return;
    }
    ctl_set_value(s->cbar, p);
    int ph = s->dc.phase;
    if (ph == DC_SWAP_DST || ph == DC_SWAP_SRC) {
        static const char *const B[2] = {"OK", "Stop"};
        char q[120];
        snprintf(q, sizeof q, "Put the %s disk in FDD%u, then OK.",
                 ph == DC_SWAP_DST ? "destination" : "source",
                 (unsigned)s->dc.src.unit);
        ctl_set_text(s->cmsg, ph == DC_SWAP_DST ? "Waiting: the destination"
                                                : "Waiting: the source");
        s->asking = true;
        dlg_ask(s->win, "Copy Disk", q, B, 2, swapped, s);
        return;
    }
    if (ph == DC_DONE) {
        char b[96], size[16];
        size_text(s->dc.total, size, sizeof size);
        snprintf(b, sizeof b, "Done: %s copied%s%s.", size,
                 s->dc.verify ? " and checked" : "",
                 s->dc.formatted ? ", formatted on the way" : "");
        copy_stopped(s, b);
        ctl_set_value(s->cbar, 100);
        return;
    }
    ctl_set_text(s->cmsg, ph == DC_READ    ? "Reading..."
                          : ph == DC_WRITE ? "Writing..."
                                           : "Checking...");
}

// ScanDisk
static void fill_vols(dm_t *s) {
    int sel = ctl_value(s->vol);
    uint8_t was = sel >= 0 && sel < s->nvols ? s->vols[sel] : DRIVE_COUNT;
    list_clear(s->vol);
    s->nvols = 0;
    int pick = 0;
    for (int i = 0; i < HD_VOLUMES + 2; i++) {
        uint8_t d = i < HD_VOLUMES
                        ? fs_hd_drive(i)
                        : (i == HD_VOLUMES ? DRIVE_FDD0 : DRIVE_FDD1);
        if (!fs_drive_mounted(d))
            continue;
        if (d == was)
            pick = s->nvols;
        s->vols[s->nvols++] = d;
        char b[32];
        const char *l = fs_drive_label(d);
        snprintf(b, sizeof b, "%s %s", g_drive_paths[d] + 1, l ? l : "");
        list_add(s->vol, b);
    }
    list_set_sel(s->vol, s->nvols ? pick : -1);
}

static void scan_enable(dm_t *s) {
    ctl_enable(s->vol, !s->checking);
    ctl_enable(s->surface, !s->checking);
    ctl_enable(s->sgo, !s->copying && s->nvols > 0);
    ctl_set_text(s->sgo, s->checking ? "Stop" : "Check");
    ctl_enable(s->sfix, !busy(s) && s->checked && s->sd.nissues > 0);
}

static void scan_start(dm_t *s) {
    int i = ctl_value(s->vol);
    if (i < 0 || i >= s->nvols)
        return;
    const char *e = sd_begin(&s->sd, s->vols[i], ctl_value(s->surface) != 0);
    if (e) {
        dlg_message(s->win, "ScanDisk", e);
        return;
    }
    s->checking = true;
    s->checked = false;
    list_clear(s->issues);
    ctl_set_value(s->sbar, 0);
    ctl_set_text(s->smsg, "Checking (nothing is written)...");
    scan_enable(s);
}

static void on_check(control *c, int ev) {
    dm_t *s = me(c);
    if (ev != EV_CLICK || !s)
        return;
    if (s->checking) {
        sd_end(&s->sd);
        s->checking = false;
        s->fixed = false;
        ctl_set_text(s->smsg, "Stopped.");
        scan_enable(s);
        return;
    }
    s->fixed = false;
    scan_start(s);
}

static void scan_done(dm_t *s) {
    s->checking = false;
    s->checked = true;
    char b[120];
    for (int i = 0; i < s->sd.nissues; i++) {
        sd_describe(&s->sd.issue[i], b, sizeof b);
        list_add(s->issues, b);
    }
    if (s->sd.more) {
        snprintf(b, sizeof b, "... and %d more", s->sd.more);
        list_add(s->issues, b);
    }
    int n = s->sd.nissues + s->sd.more;
    if (n == 0)
        snprintf(b, sizeof b, "%s%u files, %u folders: no problems.",
                 s->fixed ? "Fixed. " : "", (unsigned)s->sd.files,
                 (unsigned)s->sd.dirs);
    else
        snprintf(b, sizeof b, "%d problem%s found. Fix... to repair.", n,
                 n == 1 ? "" : "s");
    ctl_set_text(s->smsg, b);
    ctl_set_value(s->sbar, 100);
    scan_enable(s);
}

static void scan_frame(dm_t *s) {
    int p = sd_step(&s->sd);
    if (p < 0) {
        s->checking = false;
        ctl_set_text(s->smsg, s->sd.err ? s->sd.err : "Failed.");
        sd_end(&s->sd);
        scan_enable(s);
        return;
    }
    ctl_set_value(s->sbar, p);
    if (p >= 100) {
        sd_end(&s->sd);
        scan_done(s);
    }
}

/* Save, Free, Cancel */
static void fix_choice(void *user, int choice) {
    dm_t *s = user;
    if (choice > 1 || !s->checked || busy(s))
        return;
    const char *e = sd_fix(&s->sd, choice == 0);
    desktop_fs_set_dirty();
    if (e) {
        dlg_message(s->win, "ScanDisk", e);
        s->fixed = false;
    } else {
        s->fixed = true;
    }
    scan_start(s);
}

static void fix_choice2(void *user, int choice) {
    fix_choice(user, choice == 0 ? 0 : 2);
}

static void on_fix(control *c, int ev) {
    dm_t *s = me(c);
    if (ev != EV_CLICK || !s || !s->checked)
        return;
    bool lost = false;
    for (int i = 0; i < s->sd.nissues; i++)
        lost |= s->sd.issue[i].kind == SD_LOST;
    static const char *const B3[3] = {"Save", "Free", "Cancel"};
    static const char *const B2[2] = {"Fix", "Cancel"};
    if (lost)
        dlg_ask(s->win, "ScanDisk",
                "Fix the problems found?\n\nLost clusters: save them as "
                "files (FILE0000.CHK...) in the root folder, or free "
                "them?",
                B3, 3, fix_choice, s);
    else
        dlg_ask(s->win, "ScanDisk",
                "Fix the problems found?\n\nFiles sharing clusters get "
                "their own copies; sizes are made to fit.",
                B2, 2, fix_choice2, s);
}

static void refresh(dm_t *s) {
    fill_disks(s);
    pick_row(s);
    if (!s->copying)
        fill_ends(s);
    if (!s->checking)
        fill_vols(s);
    copy_enable(s);
    scan_enable(s);
}

static void on_tabs(control *c, int ev) {
    if (ev == EV_CHANGE && !busy(me(c)))
        refresh(me(c));
}

static void on_button(control *c, int ev) {
    dm_t *s = me(c);
    if (ev != EV_CLICK || !s)
        return;
    int i = list_sel(s->list);
    uint32_t d = i > 0 ? list_data(s->list, i) : 0;
    if (c->id == 1) {
        for (int k = 0; k < s->nends; k++) {
            const dc_end_t *e = &s->ends[k];
            if ((ROW_KIND(d) == R_FDD && e->kind == DC_FLOPPY &&
                 e->unit == ROW_UNIT(d)) ||
                (ROW_KIND(d) != R_FDD && e->kind == DC_DISK &&
                 e->unit == ROW_UNIT(d)))
                list_set_sel(s->from, k);
        }
        ctl_set_value(s->tabs, P_COPY);
        copy_enable(s);
    } else if (c->id == 2) {
        uint8_t v = DRIVE_COUNT;
        if (ROW_KIND(d) == R_FDD)
            v = ROW_UNIT(d) ? DRIVE_FDD1 : DRIVE_FDD0;
        else if (ROW_KIND(d) == R_PART && ROW_PART(d) < s->nparts)
            v = s->part[ROW_PART(d)].drive;
        for (int k = 0; k < s->nvols; k++)
            if (s->vols[k] == v)
                list_set_sel(s->vol, k);
        ctl_set_value(s->tabs, P_SCAN);
    } else if (c->id == 3) {
        if (!busy(s))
            fs_rescan_volumes();
        refresh(s);
    }
    wm_invalidate(s->win);
}

static void dm_frame(void *state) {
    dm_t *s = state;
    if (!s->win)
        return;
    if (s->copying)
        copy_frame(s);
    else if (s->checking)
        scan_frame(s);
    else if (s->rev != g_fs_rev)
        refresh(s);
}

static void dm_destroy(void *state) {
    dm_t *s = state;
    if (s->copying)
        dc_cancel(&s->dc);
    if (s->checking)
        sd_end(&s->sd);
    s->copying = s->checking = false;
}

static void m_close(void) { os_quit_app_by_desc(&diskmgr_app); }

static control *on(control *c, dm_t *s, int page) {
    ctl_on_page(c, s->tabs, page);
    return c;
}

static void dm_init(void *state) {
    dm_t *s = state;
    s->win = app_window(s, "Disk Manager", 10, 12, 298, 168, DARK_GRAY, 0);
    if (!s->win)
        return;
    window *w = s->win;
    s->part_unit = 0xFF;
    s->tabs = ctl_tabs(w, 4, 3, 288, "Disks|Copy Disk|ScanDisk", on_tabs);

    /* Disks */
    s->list = on(ctl_list(w, 4, 20, 288, 84, LBS_HEADER, on_list), s, P_DISKS);
    int cols[4] = {40, 84, 40, 0};
    list_set_columns(s->list, cols, 4);
    s->bar = on(ctl_custom(w, 4, 108, 288, 12, paint_bar, NULL, CS_BORDER), s,
                P_DISKS);
    s->info = on(ctl_label(w, 4, 123, 288, 9, "", 0), s, P_DISKS);
    s->b_copy = on(ctl_button(w, 4, 136, 66, 13, "Copy Disk...", 1, on_button),
                   s, P_DISKS);
    s->b_scan = on(ctl_button(w, 74, 136, 66, 13, "ScanDisk...", 2, on_button),
                   s, P_DISKS);
    on(ctl_button(w, 236, 136, 56, 13, "Refresh", 3, on_button), s, P_DISKS);

    /* Copy Disk */
    on(ctl_label(w, 8, 24, 40, 12, "From:", 0), s, P_COPY);
    s->from = on(ctl_combo(w, 48, 22, 130, on_end), s, P_COPY);
    on(ctl_label(w, 8, 40, 40, 12, "To:", 0), s, P_COPY);
    s->to = on(ctl_combo(w, 48, 38, 130, on_end), s, P_COPY);
    s->verify =
        on(ctl_check(w, 8, 56, 220, "Read it back to check it", 1, NULL), s,
           P_COPY);
    on(ctl_label(w, 8, 72, 284, 18,
                 "Every sector, so a disk that starts a computer still\n"
                 "does. A floppy is formatted as it is written.",
                 0),
       s, P_COPY);
    s->cbar = on(ctl_progress(w, 8, 96, 280, 9, 100), s, P_COPY);
    s->cmsg = on(ctl_label(w, 8, 108, 280, 9, "", 0), s, P_COPY);
    s->cgo = on(ctl_button(w, 236, 136, 56, 13, "Copy", 4, on_copy), s, P_COPY);
    ctl_style_add(s->cgo, CS_DEFAULT);

    /* ScanDisk */
    on(ctl_label(w, 8, 24, 40, 12, "Volume:", 0), s, P_SCAN);
    s->vol = on(ctl_combo(w, 52, 22, 110, NULL), s, P_SCAN);
    s->surface =
        on(ctl_check(w, 8, 38, 220, "Surface scan: read every cluster (slow)",
                     0, NULL),
           s, P_SCAN);
    s->sbar = on(ctl_progress(w, 8, 52, 284, 7, 100), s, P_SCAN);
    s->issues = on(ctl_list(w, 4, 62, 288, 58, 0, NULL), s, P_SCAN);
    s->smsg = on(ctl_label(w, 4, 123, 288, 9, "", 0), s, P_SCAN);
    s->sfix =
        on(ctl_button(w, 176, 136, 56, 13, "Fix...", 6, on_fix), s, P_SCAN);
    s->sgo =
        on(ctl_button(w, 236, 136, 56, 13, "Check", 5, on_check), s, P_SCAN);
    ctl_style_add(s->sgo, CS_DEFAULT);

    menu *f = window_add_menu(w, "File");
    menu_add_item(f, "Close", m_close);
    refresh(s);
}

app_descriptor diskmgr_app = {
    .name = "DISKMGR",
    .state_size = sizeof(dm_t),
    .init = dm_init,
    .on_frame = dm_frame,
    .destroy = dm_destroy,
    .single_instance = true,
};
