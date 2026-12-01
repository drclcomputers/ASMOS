// Copyright (c) 2026 @drclcomputers. All rights reserved.
//
// This work is licensed under the terms of the MIT license.
// For a copy, see <https://opensource.org/licenses/MIT>.

#include "ui/desktop_fs.h"
#include "config/config.h"
#include "config/runtime_config.h"
#include "fs/fs.h"
#include "lib/memory.h"
#include "lib/string.h"
#include "os/os.h"
#include "ui/fileops.h"
#include "ui/icons.h"

static desktop_item_t s_items[DESKTOP_MAX_ITEMS];
static int s_count = 0;
static bool s_dirty = false;
static uint16_t s_cluster = 0;
static bool s_inited = false;

// Internal helpers
static bool entry_is_app(const dir_entry_t *e) {
    if (e->attr & ATTR_DIRECTORY)
        return false;
    return (e->ext[0] == 'A' && e->ext[1] == 'P' && e->ext[2] == 'P');
}

static void grid_slot(int n, int *out_x, int *out_y) {
    int available_height = SCREEN_HEIGHT - MENUBAR_H - TASKBAR_H;
    int rows_avail = (available_height - ICON_START_Y) / ICON_SPACING_Y;
    if (rows_avail < 1)
        rows_avail = 1;
    int col = n / rows_avail;
    int row = n % rows_avail;
    *out_x = ICON_START_X + col * ICON_SPACING_X;
    *out_y = ICON_START_Y + row * ICON_SPACING_Y;
}

static void create_default_shortcuts(void) {
    static const char *defaults[] = {NULL};

    uint8_t saved_drive = dir_context.drive_id;
    uint16_t saved_cluster = dir_context.current_cluster;

    dir_context.drive_id = DRIVE_HDA;
    dir_context.current_cluster = s_cluster;

    for (int i = 0; defaults[i]; i++) {
        char fname[16];
        int fi = 0;
        for (int k = 0; defaults[i][k] && fi < 8; k++)
            fname[fi++] = defaults[i][k];
        fname[fi++] = '.';
        fname[fi++] = 'A';
        fname[fi++] = 'P';
        fname[fi++] = 'P';
        fname[fi] = '\0';

        fat_file_t f;
        if (fs_create(fname, &f))
            fs_close(&f);
    }

    dir_context.drive_id = saved_drive;
    dir_context.current_cluster = saved_cluster;
}

// Init / reload
void desktop_fs_init(void) {
    if (s_inited)
        return;
    s_inited = true;
    if (g_setup_mode)
        return;

    dir_entry_t de;
    bool exists = fs_find(DESKTOP_PATH, &de);

    if (!exists || !(de.attr & ATTR_DIRECTORY)) {
        uint8_t saved_drive = dir_context.drive_id;
        uint16_t saved_cluster = dir_context.current_cluster;
        dir_context.drive_id = DRIVE_HDA;
        dir_context.current_cluster = 0;

        fs_mkdir(DESKTOP_PATH);

        dir_context.drive_id = saved_drive;
        dir_context.current_cluster = saved_cluster;

        if (!fs_find(DESKTOP_PATH, &de))
            s_cluster = 0;
        else
            s_cluster = de.cluster_lo;

        create_default_shortcuts();
    } else {
        s_cluster = de.cluster_lo;
    }

    desktop_fs_reload();
}

void desktop_fs_reinit(void) {
    s_inited = false;
    desktop_fs_init();
}

void desktop_fs_reload(void) {
    s_dirty = false;
    s_count = 0;
    memset(s_items, 0, sizeof(s_items));
    if (g_setup_mode)
        return;

    dir_entry_t *raw = kmalloc(DESKTOP_MAX_ITEMS * sizeof(dir_entry_t));
    char (*names)[FS_NAME_SZ] = kmalloc(DESKTOP_MAX_ITEMS * FS_NAME_SZ);
    int raw_count = 0;
    if (raw && names)
        fs_list_dir_names(DRIVE_HDA, s_cluster, raw, names, DESKTOP_MAX_ITEMS,
                          &raw_count);

    int slot = 0;
    for (int i = 0; i < raw_count && s_count < DESKTOP_MAX_ITEMS; i++) {
        if (raw[i].name[0] == '.')
            continue;
        if (raw[i].attr & ATTR_VOLUME_ID)
            continue;
        if (raw[i].attr & ATTR_HIDDEN)
            continue;

        desktop_item_t *it = &s_items[s_count];
        memset(it, 0, sizeof(desktop_item_t));
        strcpy(it->name, names[i]);

        if (raw[i].attr & ATTR_DIRECTORY) {
            it->kind = DESKTOP_ITEM_DIR;
        } else if (entry_is_app(&raw[i])) {
            it->kind = DESKTOP_ITEM_APP; /* shown without ".APP" */
            char *dot = strrchr(it->name, '.');
            if (dot && !strcasecmp(dot, ".APP"))
                *dot = '\0';
        } else {
            it->kind = DESKTOP_ITEM_FILE;
        }

        it->used = true;
        grid_slot(slot++, &it->x, &it->y);
        s_count++;
    }
    kfree(raw);
    kfree(names);

    for (uint8_t d = DRIVE_FDD0; d <= DRIVE_NET0 && s_count < DESKTOP_MAX_ITEMS;
         d++) {
        if (!fs_drive_mounted(d))
            continue;
        desktop_item_t *it = &s_items[s_count];
        memset(it, 0, sizeof(desktop_item_t));
        strncpy(it->name, fs_drive_label(d), DESKTOP_NAME_MAX - 1);
        it->kind = DESKTOP_ITEM_FDD;
        it->drive_id = d;
        it->used = true;
        grid_slot(slot++, &it->x, &it->y);
        s_count++;
    }

    if (s_count < DESKTOP_MAX_ITEMS) { /* the Trash */
        desktop_item_t *it = &s_items[s_count];
        memset(it, 0, sizeof(desktop_item_t));
        strcpy(it->name, "Trash");
        it->kind = DESKTOP_ITEM_TRASH;
        it->full = fo_trash_count() > 0;
        it->used = true;
        it->x = SCREEN_WIDTH - ICON_SPACING_X + (ICON_SPACING_X - ICON_W) / 2 -
                ICON_START_X / 2;
        it->y = SCREEN_HEIGHT - MENUBAR_H - TASKBAR_H - ICON_SPACING_Y;
        s_count++;
    }

    /* the other hard disk volumes */
    for (int h = 1; h < HD_VOLUMES; h++) {
        uint8_t d = fs_hd_drive(h);
        if (!fs_drive_mounted(d) || s_count >= DESKTOP_MAX_ITEMS)
            continue;
        desktop_item_t *it = &s_items[s_count];
        memset(it, 0, sizeof(desktop_item_t));

        const char *lab = fs_drive_label(d);
        bool same = !strcasecmp(lab, fs_drive_label(DRIVE_HDA));
        for (int o = 1; o < HD_VOLUMES && !same; o++)
            same = o != h && fs_drive_mounted(fs_hd_drive(o)) &&
                   !strcasecmp(lab, fs_drive_label(fs_hd_drive(o)));
        strncpy(it->name, same ? g_drive_paths[d] + 1 : lab,
                DESKTOP_NAME_MAX - 1);
        it->kind = DESKTOP_ITEM_HDD;
        it->drive_id = d;
        it->used = true;
        grid_slot(slot++, &it->x, &it->y);
        s_count++;
    }
}

void desktop_fs_set_dirty(void) { s_dirty = true; }
bool desktop_fs_is_dirty(void) { return s_dirty; }

desktop_item_t *desktop_fs_items(void) { return s_items; }
int desktop_fs_count(void) { return s_count; }
uint16_t desktop_fs_cluster(void) {
    fs_select_drive(DRIVE_HDA);
    return s_cluster;
}
const char *desktop_fs_path(void) { return DESKTOP_PATH; }

// Mutations
bool desktop_fs_add_app(const char *app_name) {
    if (!app_name)
        return false;

    char fname[16];
    int fi = 0;
    for (int k = 0; app_name[k] && fi < 8; k++) {
        char c = app_name[k];
        if (c >= 'a' && c <= 'z')
            c -= 32;
        fname[fi++] = c;
    }
    fname[fi++] = '.';
    fname[fi++] = 'A';
    fname[fi++] = 'P';
    fname[fi++] = 'P';
    fname[fi] = '\0';

    uint8_t saved_drive = dir_context.drive_id;
    uint16_t saved_cluster = dir_context.current_cluster;
    dir_context.drive_id = DRIVE_HDA;
    dir_context.current_cluster = s_cluster;

    fat_file_t f;
    bool ok = fs_create(fname, &f);
    if (ok)
        fs_close(&f);

    dir_context.drive_id = saved_drive;
    dir_context.current_cluster = saved_cluster;

    if (ok)
        desktop_fs_reload();
    return ok;
}

bool desktop_fs_item_path(int idx, char *out, int sz) {
    if (idx < 0 || idx >= s_count || !s_items[idx].used)
        return false;
    desktop_item_t *it = &s_items[idx];
    if (it->kind == DESKTOP_ITEM_FDD || it->kind == DESKTOP_ITEM_HDD)
        return false;
    if (it->kind == DESKTOP_ITEM_TRASH) {
        snprintf(out, sz, "%s", FO_TRASH);
        return true;
    }
    snprintf(out, sz, "%s/%s%s", DESKTOP_PATH, it->name,
             it->kind == DESKTOP_ITEM_APP ? ".APP" : "");
    return true;
}

void desktop_fs_move_icon(int idx, int new_x, int new_y) {
    if (idx < 0 || idx >= s_count)
        return;
    s_items[idx].x = new_x;
    s_items[idx].y = new_y;
}
