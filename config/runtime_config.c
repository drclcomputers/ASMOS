// Copyright (c) 2026 @drclcomputers. All rights reserved.
//
// This work is licensed under the terms of the MIT license.
// For a copy, see <https://opensource.org/licenses/MIT>.

#include "config/runtime_config.h"
#include "config/config.h"
#include "fs/fs.h"
#include "lib/cpu.h"
#include "lib/memory.h"
#include "lib/string.h"
#include "os/os.h"
#include "os/users.h"

os_config_t g_cfg;

/* a diamond, light cyan on light blue */
void cfg_default_pattern(uint8_t out[32]) {
    static const char *rows[8] = {"...X....", "..X.X...", ".X...X..",
                                  "X.....X.", ".X...X..", "..X.X...",
                                  "...X....", "........"};
    for (int y = 0; y < 8; y++)
        for (int x = 0; x < 8; x += 2) {
            uint8_t a = rows[y][x] == 'X' ? LIGHT_CYAN : LIGHT_BLUE;
            uint8_t b = rows[y][x + 1] == 'X' ? LIGHT_CYAN : LIGHT_BLUE;
            out[y * 4 + x / 2] = (uint8_t)(a << 4 | b);
        }
}

void cfg_init_defaults(void) {
    memset(&g_cfg, 0, sizeof(g_cfg));
    g_cfg.magic = CFG_MAGIC;
    g_cfg.version = CFG_VERSION;
    g_cfg.wallpaper_pattern = WALLPAPER_DOTS;
    g_cfg.timezone_offset = 0;
    g_cfg.start_in_gui = 1;
    g_cfg.play_bootchime = 1;
    g_cfg.sound_enabled = 1;
    g_cfg.wallpaper_main_color = LIGHT_BLUE;
    g_cfg.wallpaper_secondary_color = LIGHT_CYAN;
    cfg_default_pattern(g_cfg.wall_custom);
    g_cfg.joy.deadzone = 10;
    g_cfg.filef_single_window = 1;
    g_cfg.reduce_motion = 0;
    g_cfg.classic_fonts = 0;
    g_cfg.saver_minutes = 5;
    g_cfg.saver_effect = 0;
    g_cfg.networking_enabled = 1;
    g_cfg.net_dhcp = 1;
    g_cfg.ip[0] = 10;
    g_cfg.ip[1] = 0;
    g_cfg.ip[2] = 2;
    g_cfg.ip[3] = 15;
    g_cfg.gateway[0] = 10;
    g_cfg.gateway[1] = 0;
    g_cfg.gateway[2] = 2;
    g_cfg.gateway[3] = 2;
    g_cfg.netmask[0] = 255;
    g_cfg.netmask[1] = 255;
    g_cfg.netmask[2] = 255;
    g_cfg.netmask[3] = 0;
    g_cfg.dns_server[0] = 8;
    g_cfg.dns_server[1] = 8;
    g_cfg.dns_server[2] = 8;
    g_cfg.dns_server[3] = 8;
}

void cfg_set_low_end(bool low) {
    uint8_t v = low ? 1 : 0;
    g_cfg.reduce_motion = v;
    g_cfg.outline_drag = v;
    g_cfg.clock_no_secs = v;
    g_cfg.caret_no_blink = v;
    g_cfg.no_tooltips = v;
    g_cfg.no_power_anim = v;
    g_cfg.fps_cap = low ? 1 : 0;
}

void cfg_boot(bool setup_mode) {
    cfg_init_defaults();
    if (setup_mode || !cfg_load()) {
        if (cpu_family() <= 3)
            cfg_set_low_end(true);
        if (!setup_mode)
            cfg_save();
    }
}

bool cfg_is_low_end(void) {
    return g_cfg.reduce_motion && g_cfg.outline_drag && g_cfg.clock_no_secs &&
           g_cfg.caret_no_blink && g_cfg.no_tooltips && g_cfg.fps_cap == 1;
}

int cfg_frame_ms(void) {
    static const int ms[3] = {1000 / 60, 1000 / 30, 1000 / 20};
    return ms[g_cfg.fps_cap < 3 ? g_cfg.fps_cap : 0];
}

/* a settings file into *out */
static bool read_cfg(const char *path, os_config_t *out) {
    fat_file_t f;
    if (!fs_open(path, &f))
        return false;

    os_config_t tmp = *out;
    int n = fs_read(&f, &tmp, sizeof(os_config_t));
    fs_close(&f);

    if (n < (int)__builtin_offsetof(os_config_t, wall_custom))
        return false;
    if (n < (int)__builtin_offsetof(os_config_t, joy))
        cfg_default_pattern(tmp.wall_custom);
    if (n < (int)__builtin_offsetof(os_config_t, wall_fit) + 1) {
        memset(tmp.wall_picture, 0, sizeof(tmp.wall_picture));
        tmp.wall_fit = WALL_FIT_CENTER;
    }
    if (tmp.magic != CFG_MAGIC)
        return false;

    *out = tmp;
    if (out->version < 2)
        out->filef_single_window = 0;
    return true;
}

static bool write_cfg(const char *path, os_config_t *c) {
    dir_entry_t de;
    if (fs_find(path, &de))
        fs_delete(path);

    fat_file_t f;
    if (!fs_create(path, &f))
        return false;

    c->magic = CFG_MAGIC;
    c->version = CFG_VERSION;

    int written = fs_write(&f, c, sizeof(os_config_t));
    fs_close(&f);
    return written == sizeof(os_config_t);
}

bool cfg_load(void) { return read_cfg(CFG_PATH, &g_cfg); }

bool cfg_save(void) {
    if (g_setup_mode)
        return false;
    bool ok;
    if (fs_profile()[0]) {
        char path[64];
        snprintf(path, sizeof(path), "%s/USER.CFG", fs_profile());
        ok = write_cfg(path, &g_cfg);

        os_config_t disk = g_cfg, m = g_cfg;
        if (users_current() > 0 && read_cfg(CFG_PATH, &disk))
            cfg_copy_user(&m, &disk);
        ok = write_cfg(CFG_PATH, &m) && ok;
    } else {
        ok = write_cfg(CFG_PATH, &g_cfg);
    }

    *(volatile uint8_t *)0x0602 = (uint8_t)g_video_mode;

    return ok;
}

void cfg_copy_user(os_config_t *dst, const os_config_t *src) {
    dst->wallpaper_pattern = src->wallpaper_pattern;
    dst->wallpaper_main_color = src->wallpaper_main_color;
    dst->wallpaper_secondary_color = src->wallpaper_secondary_color;
    memcpy(dst->wall_custom, src->wall_custom, sizeof(dst->wall_custom));
    memcpy(dst->wall_picture, src->wall_picture, sizeof(dst->wall_picture));
    dst->wall_fit = src->wall_fit;
    dst->sb16_volume = src->sb16_volume;
    dst->filef_single_window = src->filef_single_window;
    dst->saver_minutes = src->saver_minutes;
    dst->saver_effect = src->saver_effect;
    dst->reduce_motion = src->reduce_motion;
    dst->outline_drag = src->outline_drag;
    dst->clock_no_secs = src->clock_no_secs;
    dst->caret_no_blink = src->caret_no_blink;
    dst->no_tooltips = src->no_tooltips;
    dst->fps_cap = src->fps_cap;
    dst->clock_12h = src->clock_12h;
    dst->date_order = src->date_order;
    dst->mouse = src->mouse;
}

void cfg_load_user(const char *path) {
    os_config_t u = g_cfg;
    bool got = false;
    if (path && path[0]) {
        got = read_cfg(path, &u);
    } else {
        got = read_cfg(CFG_PATH, &u);
    }
    if (!got) {
        os_config_t keep = g_cfg;
        cfg_init_defaults();
        if (cpu_family() <= 3)
            cfg_set_low_end(true);
        u = g_cfg;
        g_cfg = keep;
    }
    cfg_copy_user(&g_cfg, &u);
}

void cfg_time_text(const time_full_t *t, bool secs, char *out, int sz) {
    int h = t->hours;
    if (!g_cfg.clock_12h) {
        if (secs)
            snprintf(out, (size_t)sz, "%02d:%02d:%02d", h, t->minutes,
                     t->seconds);
        else
            snprintf(out, (size_t)sz, "%02d:%02d", h, t->minutes);
        return;
    }
    const char *ap = h < 12 ? "AM" : "PM";
    h %= 12;
    if (!h)
        h = 12;
    if (secs)
        snprintf(out, (size_t)sz, "%d:%02d:%02d %s", h, t->minutes, t->seconds,
                 ap);
    else
        snprintf(out, (size_t)sz, "%d:%02d %s", h, t->minutes, ap);
}

void cfg_date_text(const time_full_t *t, char *out, int sz) {
    switch (g_cfg.date_order) {
    case DATE_MDY:
        snprintf(out, (size_t)sz, "%02d/%02d/%04d", t->month, t->day,
                 (int)t->year);
        break;
    case DATE_YMD:
        snprintf(out, (size_t)sz, "%04d-%02d-%02d", (int)t->year, t->month,
                 t->day);
        break;
    default:
        snprintf(out, (size_t)sz, "%02d/%02d/%04d", t->day, t->month,
                 (int)t->year);
        break;
    }
}
