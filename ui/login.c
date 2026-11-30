// Copyright (c) 2026 @drclcomputers. All rights reserved.
//
// This work is licensed under the terms of the MIT license.
// For a copy, see <https://opensource.org/licenses/MIT>.

#include "ui/login.h"

#include "config/config.h"
#include "config/runtime_config.h"
#include "drivers/gpu.h"
#include "drivers/keyboard.h"
#include "drivers/mouse.h"
#include "fs/fs.h"
#include "lib/alloc.h"
#include "lib/graphics.h"
#include "lib/image.h"
#include "lib/string.h"
#include "lib/time.h"
#include "os/os.h"
#include "os/users.h"
#include "ui/desktop.h"
#include "ui/effects.h"
#include "ui/uifont.h"
#include "ui/window.h"

#define BOX_W 204
#define BOX_H 100
#define FIELD_MAX 31
#define PIC 32

extern int running_app_count;

static bool s_up, s_lock;

/* the animations */
enum { FX_NONE, FX_FADE, FX_OPEN, FX_CLOSE };
#define FADE_MS 500
#define ZOOM_MS 250
static int s_fx;
static uint32_t s_fx_t0;

static void fx_start(int fx) {
    s_fx = fx_on() ? fx : FX_NONE;
    s_fx_t0 = time_millis();
}
static char s_user[USER_NAME_MAX + 1], s_pw[FIELD_MAX + 1];
static int s_focus;
static char s_msg[64];
static int s_x, s_y;

static uint8_t s_pic[PIC * PIC];
static int s_pic_for = -2;
static bool s_pic_ok;

static void load_picture(int i) {
    s_pic_for = i;
    s_pic_ok = false;
    if (i < 0 || !users_has_picture(i))
        return;
    char path[FS_PATH_SZ];
    users_picture_path(i, path, sizeof(path));
    fat_file_t f;
    if (!fs_open(path, &f))
        return;
    uint32_t n = f.entry.file_size;
    uint8_t *b = n && n <= 65536 ? kmalloc(n) : NULL;
    if (b && fs_read(&f, b, (int)n) == (int)n) {
        static uint8_t pal[256][3];
        int np = gpu_palette(pal, 256);
        image_target_t t = {(const uint8_t (*)[3])pal, np,   np <= 16,
                            {192, 192, 192},           NULL, NULL};
        s_pic_ok = image_decode(b, n, s_pic, PIC, PIC, PIC, &t) == NULL;
    }
    fs_close(&f);
    kfree(b);
}

void login_show(bool lock) {
    s_up = true;
    s_lock = lock && users_me();
    s_pw[0] = 0;
    s_msg[0] = 0;
    if (s_lock)
        strlcpy(s_user, users_me()->name, sizeof(s_user));
    else if (!s_user[0] && users_count())
        strlcpy(s_user, users_get(0)->name, sizeof(s_user));
    s_focus = s_user[0] ? 1 : 0;
    s_pic_for = -2;
    fx_start(FX_OPEN);
}

void login_fade_in(void) {
    if (s_up)
        fx_start(FX_FADE);
}

bool login_active(void) { return s_up; }
bool login_animating(void) { return s_fx != FX_NONE; }
bool login_locked(void) { return s_up && s_lock; }
const char *login_message(void) { return s_msg; }

void login_fill(const char *user, const char *password) {
    if (user && !s_lock)
        strlcpy(s_user, user, sizeof(s_user));
    if (password)
        strlcpy(s_pw, password, sizeof(s_pw));
}

static void close_box(void) {
    s_up = false;
    s_pw[0] = 0;
    s_msg[0] = 0;
    fx_start(FX_CLOSE);
    wm_invalidate_all();
}

void login_submit(void) {
    int i = users_find(s_user);
    if (s_lock) {
        if (!users_check(users_current(), s_pw))
            snprintf(s_msg, sizeof(s_msg), "That password is not right.");
        else
            close_box();
        s_pw[0] = 0;
        return;
    }
    if (running_app_count > 0) {
        snprintf(s_msg, sizeof(s_msg), "The apps are closing...");
        return;
    }
    if (i < 0)
        snprintf(s_msg, sizeof(s_msg), "There is no user by that name.");
    else if (!users_check(i, s_pw))
        snprintf(s_msg, sizeof(s_msg), "That password is not right.");
    else {
        strlcpy(s_user, users_get(i)->name, sizeof(s_user));
        close_box();
        users_log_on(i);
    }
    s_pw[0] = 0;
}

// input
static bool inside(int x, int y, int w, int h) {
    return mouse.x >= x && mouse.x < x + w && mouse.y >= y && mouse.y < y + h;
}

#define FIELD_X (s_x + 96)
#define FIELD_W (BOX_W - 104)
#define USER_Y (s_y + 20)
#define PW_Y (s_y + 36)
#define BTN_Y (s_y + BOX_H - 19)
#define OK_X (s_x + BOX_W - 56)
#define OFF_X (s_x + 8)

static void keys(void) {
    if (!kb.key_pressed)
        return;
    uint8_t sc = kb.last_scancode;
    char *f = s_focus ? s_pw : s_user;
    int max = s_focus ? FIELD_MAX : USER_NAME_MAX;
    int n = (int)strlen(f);
    if (sc == ENTER) {
        if (!s_focus && !s_lock)
            s_focus = 1;
        else
            login_submit();
    } else if (sc == TAB) {
        s_focus = s_lock ? 1 : !s_focus;
    } else if (sc == BACKSPACE) {
        if (n)
            f[n - 1] = 0;
    } else if (sc == ESC) {
        s_pw[0] = 0;
    } else if (kb.last_char >= ' ' && (uint8_t)kb.last_char < 127 && !kb.ctrl &&
               n < max && !(s_focus == 0 && s_lock)) {
        f[n] = kb.last_char;
        f[n + 1] = 0;
    }
    kb.key_pressed = false;
}

static void clicks(void) {
    if (!mouse.left_clicked)
        return;
    if (inside(FIELD_X, USER_Y, FIELD_W, 12) && !s_lock)
        s_focus = 0;
    else if (inside(FIELD_X, PW_Y, FIELD_W, 12))
        s_focus = 1;
    else if (inside(OK_X, BTN_Y, 48, 13))
        login_submit();
    else if (!s_lock && inside(OFF_X, BTN_Y, 60, 13))
        desktop_power(false);
    mouse.left_clicked = false;
}

// drawing
static void box_pos(void) {
    s_x = (SCREEN_WIDTH - BOX_W) / 2;
    s_y = (SCREEN_HEIGHT - BOX_H) / 2;
}

static void bevel(int x, int y, int w, int h, bool down) {
    fill_rect(x, y, w, h, LIGHT_GRAY);
    draw_line(x, y, x + w - 1, y, down ? DARK_GRAY : WHITE);
    draw_line(x, y, x, y + h - 1, down ? DARK_GRAY : WHITE);
    draw_line(x, y + h - 1, x + w - 1, y + h - 1, down ? WHITE : DARK_GRAY);
    draw_line(x + w - 1, y, x + w - 1, y + h - 1, down ? WHITE : DARK_GRAY);
}

static void button(int x, int y, int w, const char *t, bool def) {
    bevel(x, y, w, 13, false);
    if (def)
        draw_rect(x - 1, y - 1, w + 2, 15, BLACK);
    draw_string(x + (w - text_width(t, UI_FONT_SMALL)) / 2, y + 3, t, BLACK,
                UI_FONT_SMALL);
}

static void field(int y, const char *label, const char *text, bool pw,
                  bool focus, bool off) {
    draw_string(s_x + 48, y + 2, label, BLACK, UI_FONT_SMALL);
    fill_rect(FIELD_X, y, FIELD_W, 12, off ? LIGHT_GRAY : WHITE);
    draw_rect(FIELD_X, y, FIELD_W, 12, DARK_GRAY);
    char shown[FIELD_MAX + 1];
    int n = (int)strlen(text);
    for (int k = 0; k < n; k++)
        shown[k] = pw ? '*' : text[k];
    shown[n] = 0;
    int tw = text_width(shown, UI_FONT_SMALL);
    draw_string(FIELD_X + 3, y + 2, shown, off ? DARK_GRAY : BLACK,
                UI_FONT_SMALL);
    if (focus && (time_millis() / 500) % 2 == 0)
        fill_rect(FIELD_X + 3 + tw, y + 2, 1, 8, BLACK);
}

static void draw(void) {
    gfx_reset_clip();
    draw_wallpaper_pattern();
    box_pos();
    fill_rect(s_x + 3, s_y + 3, BOX_W, BOX_H, BLACK);
    bevel(s_x, s_y, BOX_W, BOX_H, false);
    draw_rect(s_x, s_y, BOX_W, BOX_H, BLACK);
    fill_rect(s_x + 1, s_y + 1, BOX_W - 2, 11, BLUE);
    const char *title = s_lock ? "ASMOS is locked" : "Log On to ASMOS";
    draw_string(s_x + 5, s_y + 3, title, WHITE, UI_FONT_BOLD);

    int who = users_find(s_user);
    if (who != s_pic_for)
        load_picture(who);
    if (s_pic_ok) {
        draw_rect(s_x + 7, s_y + 19, PIC + 2, PIC + 2, DARK_GRAY);
        draw_pixels(s_x + 8, s_y + 20, PIC, PIC, s_pic, PIC);
    }

    field(USER_Y, "User:", s_user, false, s_focus == 0, s_lock);
    field(PW_Y, "Password:", s_pw, true, s_focus == 1, false);
    if (s_msg[0])
        draw_string(s_x + 48, s_y + 54, s_msg, RED, UI_FONT_SMALL);
    else if (s_lock)
        draw_string(s_x + 48, s_y + 54, "Type your password.", DARK_GRAY,
                    UI_FONT_SMALL);
    else if (running_app_count > 0)
        draw_string(s_x + 48, s_y + 54, "The apps are closing...", DARK_GRAY,
                    UI_FONT_SMALL);
    button(OK_X, BTN_Y, 48, "OK", true);
    if (!s_lock)
        button(OFF_X, BTN_Y, 60, "Shut Down", false);
}

/* a frame of the animation */
static bool animate(void) {
    uint32_t t = time_millis() - s_fx_t0;
    box_pos();
    if (s_fx == FX_FADE) {
        if (t >= FADE_MS) {
            fx_start(FX_OPEN);
            return true;
        }
        fx_dissolve(1 + (int)(t * 16 / FADE_MS), cfg_wall_px);
        const char *m = "Logging off...";
        int w = text_width(m, UI_FONT_BOLD) + 16;
        int x = (SCREEN_WIDTH - w) / 2, y = SCREEN_HEIGHT / 2 - 8;
        fill_rect(x, y, w, 16, BLUE);
        draw_rect(x, y, w, 16, BLACK);
        draw_string(x + 8, y + 4, m, WHITE, UI_FONT_BOLD);
        return true;
    }
    if (t >= ZOOM_MS) {
        s_fx = FX_NONE;
        return false;
    }
    int step = 1 + (int)(t * 8 / ZOOM_MS);
    gfx_reset_clip();
    draw_wallpaper_pattern();
    fx_zoom(s_x, s_y, BOX_W, BOX_H, s_fx == FX_OPEN ? step : 9 - step, 8,
            BLACK);
    return true;
}

bool login_update(void) {
    if (s_fx == FX_CLOSE) {
        if (animate())
            return true;
        wm_invalidate_all();
        return false;
    }
    if (!s_up)
        return false;
    if (s_fx != FX_NONE && animate()) {
        kb.key_pressed = false;
        mouse.left_clicked = false;
        return true;
    }
    keys();
    clicks();
    if (!s_up)
        return s_fx == FX_CLOSE;
    if (!s_lock && running_app_count == 0 &&
        !strcmp(s_msg, "The apps are closing..."))
        s_msg[0] = 0;
    draw();
    return true;
}
