// Copyright (c) 2026 @drclcomputers. All rights reserved.
//
// This work is licensed under the terms of the MIT license.
// For a copy, see <https://opensource.org/licenses/MIT>.

#include "ui/wallpic.h"
#include "config/config.h"
#include "config/runtime_config.h"
#include "drivers/gpu.h"
#include "fs/fs.h"
#include "lib/alloc.h"
#include "lib/bmp.h"
#include "lib/graphics.h"
#include "lib/image.h"
#include "lib/string.h"

#define MAX_FILE (4u << 20)

static uint8_t *s_pix;
static int s_w, s_h;
static struct {
    char path[sizeof(g_cfg.wall_picture)];
    int fit, sw, sh, mode;
    bool tried;
} s_for;

const char *wallpic_set(const char *path) {
    if (strlen(path) >= sizeof(g_cfg.wall_picture))
        return "The picture's path is too long for the desktop.";
    const char *e = wallpic_check(path);
    if (e)
        return e;
    snprintf(g_cfg.wall_picture, sizeof(g_cfg.wall_picture), "%s", path);
    g_cfg.wallpaper_pattern = WALLPAPER_PICTURE;
    wallpic_forget();
    cfg_save();
    return NULL;
}

void wallpic_forget(void) {
    kfree(s_pix);
    s_pix = NULL;
    s_for.tried = false;
}

static bool same_key(void) {
    return s_for.tried && !strcmp(s_for.path, g_cfg.wall_picture) &&
           s_for.fit == g_cfg.wall_fit && s_for.sw == SCREEN_WIDTH &&
           s_for.sh == SCREEN_HEIGHT && s_for.mode == g_video_mode;
}

static uint8_t *read_file(const char *path, uint32_t *n) {
    fat_file_t f;
    if (!fs_open(path, &f))
        return NULL;
    *n = f.entry.file_size;
    uint8_t *b = *n && *n <= MAX_FILE ? kmalloc(*n) : NULL;
    if (b && fs_read(&f, b, (int)*n) != (int)*n) {
        kfree(b);
        b = NULL;
    }
    fs_close(&f);
    return b;
}

static void shown_size(int w, int h, int *dw, int *dh) {
    int sw = SCREEN_WIDTH, sh = SCREEN_HEIGHT;
    if (g_cfg.wall_fit == WALL_FIT_STRETCH) {
        *dw = sw, *dh = sh;
        return;
    }
    *dw = w, *dh = h;
    if (w > sw || h > sh) {
        if ((uint32_t)w * sh > (uint32_t)h * sw)
            *dw = sw, *dh = (int)((uint32_t)h * sw / w);
        else
            *dh = sh, *dw = (int)((uint32_t)w * sh / h);
    }
    if (*dw < 1)
        *dw = 1;
    if (*dh < 1)
        *dh = 1;
}

static bool load(void) {
    if (same_key())
        return s_pix != NULL;
    wallpic_forget();
    s_for.tried = true;
    memcpy(s_for.path, g_cfg.wall_picture, sizeof(s_for.path));
    s_for.path[sizeof(s_for.path) - 1] = 0;
    s_for.fit = g_cfg.wall_fit;
    s_for.sw = SCREEN_WIDTH;
    s_for.sh = SCREEN_HEIGHT;
    s_for.mode = g_video_mode;
    if (!s_for.path[0])
        return false;

    static uint8_t pal[256][3];
    int np = gpu_palette(pal, 256);
    uint32_t n = 0;
    uint8_t *b = read_file(s_for.path, &n);
    int w = 0, h = 0;
    if (b && !image_info(b, n, &w, &h) && w > 0 && h > 0) {
        int dw, dh;
        shown_size(w, h, &dw, &dh);
        s_pix = kmalloc((uint32_t)dw * dh);
        image_target_t t = {
            (const uint8_t (*)[3])pal, np, np <= 16, {0, 0, 0}, NULL, NULL};
        if (s_pix && !image_decode(b, n, s_pix, dw, dh, dw, &t)) {
            s_w = dw, s_h = dh;
            kfree(b);
            return true;
        }
        kfree(s_pix);
        s_pix = NULL;
    }
    kfree(b);

    bmp_info_t bi;
    if (bmp_open(s_for.path, &bi))
        return false;
    int dw = bi.w < SCREEN_WIDTH ? bi.w : SCREEN_WIDTH;
    int dh = bi.h < SCREEN_HEIGHT ? bi.h : SCREEN_HEIGHT;
    s_pix = kmalloc((uint32_t)dw * dh);
    bmp_target_t bt = {(const uint8_t (*)[3])pal, np, 0, np <= 16};
    if (!s_pix || bmp_read_all(s_for.path, &bi, &bt, s_pix, dw, dh, dw)) {
        kfree(s_pix);
        s_pix = NULL;
        return false;
    }
    s_w = dw, s_h = dh;
    return true;
}

const char *wallpic_check(const char *path) {
    uint32_t n = 0;
    uint8_t *b = read_file(path, &n);
    int w = 0, h = 0;
    const char *e = NULL;
    if (!b) {
        bmp_info_t bi;
        e = n > MAX_FILE && !bmp_open(path, &bi)
                ? NULL
                : (n > MAX_FILE ? "The picture is too big (4 MB at most)."
                                : "The picture can't be read.");
    } else {
        e = image_info(b, n, &w, &h);
        if (e && image_kind(b, n) == IMAGE_BMP) {
            bmp_info_t bi;
            e = bmp_open(path, &bi);
        }
    }
    kfree(b);
    return e;
}

static inline uint8_t px(int x, int y, int ox, int oy) {
    if (g_cfg.wall_fit == WALL_FIT_TILE)
        return s_pix[(y % s_h) * s_w + x % s_w];
    x -= ox, y -= oy;
    if (x < 0 || y < 0 || x >= s_w || y >= s_h)
        return g_cfg.wallpaper_main_color;
    return s_pix[y * s_w + x];
}

bool wallpic_draw(void) {
    if (!load())
        return false;
    int sw = SCREEN_WIDTH, sh = SCREEN_HEIGHT;
    if (g_cfg.wall_fit == WALL_FIT_TILE) {
        for (int y = 0; y < sh; y += s_h)
            for (int x = 0; x < sw; x += s_w)
                draw_pixels(x, y, x + s_w <= sw ? s_w : sw - x,
                            y + s_h <= sh ? s_h : sh - y, s_pix, s_w);
        return true;
    }
    int ox = (sw - s_w) / 2, oy = (sh - s_h) / 2;
    if (s_w < sw || s_h < sh)
        clear_screen(g_cfg.wallpaper_main_color);
    draw_pixels(ox, oy, s_w, s_h, s_pix, s_w);
    return true;
}

void wallpic_draw_scaled(int x, int y, int w, int h) {
    if (w <= 0 || h <= 0)
        return;
    if (!load()) {
        fill_rect(x, y, w, h, g_cfg.wallpaper_main_color);
        return;
    }
    static uint8_t row[800];
    if (w > (int)sizeof(row))
        w = sizeof(row);
    int sw = SCREEN_WIDTH, sh = SCREEN_HEIGHT;
    int ox = (sw - s_w) / 2, oy = (sh - s_h) / 2;
    for (int yy = 0; yy < h; yy++) {
        int sy = yy * sh / h;
        for (int xx = 0; xx < w; xx++)
            row[xx] = px(xx * sw / w, sy, ox, oy);
        draw_pixels(x, y + yy, w, 1, row, w);
    }
}
