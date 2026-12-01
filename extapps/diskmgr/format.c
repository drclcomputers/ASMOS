// Copyright (c) 2026 @drclcomputers. All rights reserved.
//
// This work is licensed under the terms of the MIT license.
// For a copy, see <https://opensource.org/licenses/MIT>.

/* Disk Manager's Format page (what was Format Disk): a floppy, in the
 * sizes its drive takes (the kernel's fs/fdformat, a track a frame), or a
 * whole hard disk erased into one empty volume (never the one ASMOS runs
 * from) */

#include "extapps/shim_sys.h"

#include "extapps/diskmgr/dm.h"

static uint8_t drive_of(dm_t *s) {
    int i = ctl_value(s->fdrive);
    return i >= 0 && i < s->nids ? s->ids[i] : DRIVE_COUNT;
}
static int unit_of(dm_t *s) { return drive_of(s) == DRIVE_FDD1; }
static bool is_disk(dm_t *s) {
    uint8_t d = drive_of(s);
    return d >= HD_ID && d != DRIVE_COUNT;
}
static uint8_t disk_of(dm_t *s) { return (uint8_t)(drive_of(s) - HD_ID); }
static const char *name_of(uint8_t d) {
    static char b[12];
    if (d == DRIVE_FDD0 || d == DRIVE_FDD1)
        return d == DRIVE_FDD0 ? "FDD0" : "FDD1";
    snprintf(b, sizeof(b), "Disk %u", (unsigned)(d - HD_ID) + 1);
    return b;
}

static void fill_disk(dm_t *s) {
    inst_disk_t d;
    inst_probe(disk_of(s), &d);
    char b[48];
    snprintf(b, sizeof(b), "%u MB", (unsigned)(d.new_sectors / 2048));
    list_add(s->fsize, b);
    list_set_sel(s->fsize, 0);
    s->nsizes = 0;
    ctl_set_value(s->fquick, 1);
    ctl_enable(s->fquick, false);
    ctl_enable(s->fsize, false);
    ctl_enable(s->fgo, d.new_sectors > 0 && !s->copying && !s->checking);
    ctl_set_text(s->fmsg, d.new_sectors
                              ? "Everything on it will be erased: every "
                                "partition."
                              : "It is too small (5 MB at least).");
}

static void fill_sizes(dm_t *s) {
    int u = unit_of(s);
    list_clear(s->fsize);
    ctl_enable(s->fquick, !s->formatting);
    ctl_enable(s->fsize, !s->formatting);
    if (is_disk(s)) {
        fill_disk(s);
        return;
    }
    if (drive_of(s) == DRIVE_COUNT) {
        s->nsizes = 0;
        ctl_enable(s->fgo, false);
        ctl_set_text(s->fmsg, "There is no drive to format.");
        return;
    }
    s->nsizes = fdd_drive_formats((uint8_t)u, s->sizes);
    for (int i = 0; i < s->nsizes; i++)
        list_add(s->fsize, FDD_FORMATS[s->sizes[i]].name);
    int pick = 0;
    for (int i = 0; i < s->nsizes; i++)
        if (s->sizes[i] == fdd_media((uint8_t)u))
            pick = i;
    list_set_sel(s->fsize, s->nsizes ? pick : -1);
    ctl_enable(s->fgo, s->nsizes > 0 && !s->copying && !s->checking);
    ctl_set_text(s->fmsg, s->nsizes ? "Everything on the disk will be erased."
                                    : "There is no such floppy drive.");
}

static void on_drive(control *c, int ev) {
    if (ev == EV_CHANGE)
        fill_sizes(me(c));
}

void format_enable(dm_t *s) {
    bool idle = !s->copying && !s->checking;
    ctl_enable(s->fdrive, !s->formatting && idle);
    ctl_enable(s->flabel, !s->formatting && idle);
    if (s->formatting || !idle) {
        ctl_enable(s->fsize, false);
        ctl_enable(s->fquick, false);
    }
    ctl_enable(s->fgo, s->formatting || (idle && s->nids > 0));
    ctl_set_text(s->fgo, s->formatting ? "Stop" : "Format");
    ctl_enable(s->b_fmt, idle);
}

static void set_busy(dm_t *s, bool on) {
    s->formatting = on;
    format_enable(s);
    refresh(s);
}

void format_fill(dm_t *s) {
    uint8_t was = drive_of(s);
    list_clear(s->fdrive);
    s->nids = 0;
    int tmp[FDD_MAX_FORMATS], pick = 0;
    for (uint8_t u = 0; u < 2; u++)
        if (fdd_is_present(u) && fdd_drive_formats(u, tmp) > 0) {
            s->ids[s->nids++] = u ? DRIVE_FDD1 : DRIVE_FDD0;
            list_add(s->fdrive, u ? "FDD1" : "FDD0");
        }
    int home = home_unit();
    for (int u = 0; u < ata_unit_count() && s->nids < 2 + ATA_MAX_DISKS; u++)
        if (u != home && ata_unit((uint8_t)u)) {
            s->ids[s->nids++] = (uint8_t)(HD_ID + u);
            list_add(s->fdrive, name_of((uint8_t)(HD_ID + u)));
        }
    for (int i = 0; i < s->nids; i++)
        if (s->ids[i] == was)
            pick = i;
    list_set_sel(s->fdrive, s->nids ? pick : -1);
    fill_sizes(s);
}

void format_pick(dm_t *s, uint8_t id) {
    for (int i = 0; i < s->nids; i++)
        if (s->ids[i] == id) {
            list_set_sel(s->fdrive, i);
            fill_sizes(s);
        }
}

static void disk_progress(void *user, int pct, const char *what) {
    dm_t *s = user;
    (void)what;
    ctl_set_value(s->fbar, pct * 4);
}

static void go_disk(dm_t *s) {
    ctl_set_value(s->fbar, 0);
    uint8_t unit = disk_of(s);
    const char *err =
        inst_erase_label(unit, ctl_text(s->flabel), disk_progress, s);
    fs_rescan_volumes();
    fs_part_t p[2];
    uint8_t made =
        !err && fs_list_partitions(unit, p, 2) > 0 ? p[0].drive : DRIVE_COUNT;
    bool ok = made < DRIVE_COUNT && fs_drive_mounted(made);
    ctl_set_value(s->fbar, ok ? 100 : 0);
    desktop_fs_set_dirty();
    refresh(s);
    if (!ok) {
        ctl_set_text(s->fmsg, "Failed.");
        dlg_message(s->win, "Format",
                    err ? err : "The disk was erased but can't be read.");
        return;
    }
    uint32_t total = 0, used = 0;
    char b[64];
    if (fs_get_usage_drive(made, &total, &used))
        snprintf(b, sizeof(b), "Done: %s, %u KB free.", g_drive_paths[made] + 1,
                 (unsigned)((total - used) / 1024));
    else
        strcpy(b, "Done.");
    ctl_set_text(s->fmsg, b);
}

static void go(void *user, bool yes) {
    dm_t *s = user;
    if (!yes)
        return;
    if (is_disk(s)) {
        go_disk(s);
        return;
    }
    int i = ctl_value(s->fsize);
    if (i < 0 || i >= s->nsizes)
        return;
    if (!fdformat_begin(&s->f, drive_of(s), s->sizes[i], ctl_text(s->flabel),
                        ctl_value(s->fquick) != 0)) {
        ctl_set_value(s->fbar, 0);
        ctl_set_text(s->fmsg, "Not formatted.");
        dlg_message(s->win, "Format", s->f.err);
        return;
    }
    ctl_set_value(s->fbar, 0);
    ctl_set_text(s->fmsg, ctl_value(s->fquick) ? "Writing the file system..."
                                               : "Formatting...");
    set_busy(s, true);
}

static void on_go(control *c, int ev) {
    dm_t *s = me(c);
    if (ev != EV_CLICK || !s)
        return;
    if (s->formatting) {
        set_busy(s, false);
        ctl_set_text(s->fmsg, "Stopped. Format it again before use.");
        return;
    }
    char q[240];
    if (is_disk(s)) {
        const ata_disk_t *a = ata_unit(disk_of(s));
        snprintf(q, sizeof(q),
                 "Erase the hard disk %s (%s) and make it one empty "
                 "volume?\n\nEverything on it will be lost: every "
                 "partition, every file.",
                 name_of(drive_of(s)), a ? a->model : "?");
    } else {
        int i = ctl_value(s->fsize);
        if (i < 0 || i >= s->nsizes)
            return;
        int media = s->sizes[i];
        bool dd525 = media == FDD_MEDIA_720K &&
                     fdd_drive_kind((uint8_t)unit_of(s)) == FDD_MEDIA_1200K;
        snprintf(q, sizeof(q),
                 "Format the disk in %s as %s?\n\nEverything on it will "
                 "be erased.%s",
                 name_of(drive_of(s)), FDD_FORMATS[media].name,
                 dd525 ? "\n(720 KB needs a 96 tpi double-density disk, "
                         "not a 1.2 MB one.)"
                       : "");
    }
    dlg_confirm(s->win, "Format", q, go, s);
}

void format_frame(dm_t *s) {
    int pct = fdformat_step(&s->f);
    if (pct < 0) {
        set_busy(s, false);
        ctl_set_text(s->fmsg, "Failed.");
        dlg_message(s->win, "Format", s->f.err);
        return;
    }
    ctl_set_value(s->fbar, pct);
    if (pct >= 100) {
        const fdd_format_t *fm = &FDD_FORMATS[s->f.media];
        uint32_t data = (uint32_t)(fm->spt * fm->heads * fm->tracks) - 1 -
                        2u * fm->fat_sectors - fm->root_entries / 16;
        char b[64];
        set_busy(s, false);
        desktop_fs_set_dirty();
        snprintf(b, sizeof(b), "Done: %u bytes free.", (unsigned)(data * 512));
        ctl_set_text(s->fmsg, b);
    } else if (!s->f.quick) {
        char b[48];
        snprintf(b, sizeof(b), "Formatting track %d of %d...", s->f.track,
                 s->f.tracks);
        ctl_set_text(s->fmsg, b);
    }
}

void format_page(dm_t *s, window *w, control *(*on)(control *, dm_t *, int)) {
    on(ctl_label(w, 8, 24, 50, 12, "Drive:", 0), s, P_FORMAT);
    s->fdrive = on(ctl_combo(w, 60, 22, 80, on_drive), s, P_FORMAT);
    on(ctl_label(w, 8, 40, 50, 12, "Size:", 0), s, P_FORMAT);
    s->fsize = on(ctl_combo(w, 60, 38, 80, NULL), s, P_FORMAT);
    on(ctl_label(w, 8, 56, 50, 12, "Label:", 0), s, P_FORMAT);
    s->flabel =
        on(ctl_edit(w, 60, 54, 80, 12, "", 11, ES_UPPER, NULL), s, P_FORMAT);
    s->fquick =
        on(ctl_check(w, 8, 72, 220, "Quick (only erase the files)", 0, NULL), s,
           P_FORMAT);
    ctl_set_tooltip(s->fquick, "For a disk that is already formatted");
    s->fbar = on(ctl_progress(w, 8, 96, 280, 9, 100), s, P_FORMAT);
    s->fmsg = on(ctl_label(w, 8, 108, 280, 9, "", 0), s, P_FORMAT);
    s->fgo =
        on(ctl_button(w, 236, 136, 56, 13, "Format", 8, on_go), s, P_FORMAT);
    ctl_style_add(s->fgo, CS_DEFAULT);
}
