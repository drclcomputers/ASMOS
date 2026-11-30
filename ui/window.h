// Copyright (c) 2026 @drclcomputers. All rights reserved.
//
// This work is licensed under the terms of the MIT license.
// For a copy, see <https://opensource.org/licenses/MIT>.

#ifndef WINDOW_H
#define WINDOW_H

#include "lib/core.h"
#include "lib/string.h"

#include "config/config.h"
#include "ui/controls.h"
#include "ui/menubar.h"

#define TITLEBAR_H 16

#define MAX_WINDOWS 64
#define MAX_WIN_MENUS 16
#define RESIZE_BUTTON 11

#define WIN_ANIM_NONE 0
#define WIN_ANIM_OPEN 1
#define WIN_ANIM_CLOSE 2
#define WIN_ANIM_MINIMIZE 3
#define WIN_ANIM_RESTORE 4

typedef struct window window;

typedef bool (*win_callback_t)(window *win);

typedef struct {
    int x, y;
    int w, h;
    int min_w, max_w;
    int min_h, max_h;
    bool resizable;
    const char *title;
    uint8_t title_color;
    uint8_t bar_color;
    uint8_t content_color;
    bool visible;
    bool pinned_bottom;
    win_callback_t on_close;
    win_callback_t on_minimize;
    void *app_instance;
} window_spec_t;

struct window {
    int x, y;
    int w, h;
    int min_w, max_w;
    int min_h, max_h;

    const char *title;
    uint8_t title_color;
    uint8_t bar_color;
    uint8_t content_color;

    bool visible;
    bool visible_buttons;
    bool minimized;
    bool dragging;
    bool resizing;
    bool resizable;
    int show_order;
    bool pinned_bottom;
    bool animate_open_close;
    uint8_t anim_state;
    uint8_t anim_frame;
    uint8_t anim_no_of_frames;

    win_callback_t on_close;
    win_callback_t on_minimize;

    void (*on_draw)(struct window *win, void *userdata);
    void *on_draw_userdata;

    menu win_menus[MAX_WIN_MENUS];
    int win_menu_count;
    void *app_instance;

    control *controls;          /* creation order = tab order = paint order */
    control *focus;             /* control with keyboard focus             */
    void *userdata;             /* app state; default control->user        */
    void *dyn_state;            /* set for windows of dynamic .APP apps    */
    struct window *modal_child; /* open dialog blocking this window   */
    struct window *modal_owner; /* for dialogs: the window they block */
    bool fit_pending; /* shrink/move onto the screen before first draw */

    /* WindowShade: double-click the title bar to roll up to it */
    bool shaded;
    uint32_t title_click_t; /* last click on the title bar (ms) */
    bool zoomed;
    int zx, zy, zw, zh;

    /* lazy redraw (see wm_compose): */
    bool dirty;       /* wm_invalidate(): draw it on the next frame        */
    bool lazy_custom; /* custom-drawn content only changes in handlers or
                         with wm_invalidate(); else it is drawn every frame */
    uint32_t sig;     /* what was last drawn (title, controls)             */

    /* outline move/resize (Settings > Performance) */
    bool band;
    int bx, by, bw, bh;

    /* an app's main window comes back where it was last closed */
    char pos_key[24];
    int pos_x0, pos_y0;

    /* closing asks to save the changes first: wm_ask_save, wm_set_unsaved */
    bool (*save_changes)(struct window *win); /* NULL: it never asks */
    bool unsaved;
    bool close_saving;
};

static inline int win_shown_h(const window *w) {
    return w->shaded ? TITLEBAR_H + 1 : w->h;
}

extern window *win_stack[MAX_WINDOWS];
extern int win_count;
extern window *focused_window;

bool is_desktop_focused();
window *wm_click_window(void);
window *wm_window_at(int mx, int my);
/* Alt+Tab / Alt+Shift+Tab */
bool wm_switcher_key(void);
bool wm_switcher_active(void);

void wm_init(void);
window *wm_register(const window_spec_t *spec);

void wm_unregister(window *win);

void wm_set_launch_key(const char *name);
const char *wm_take_launch_key(void);

bool wm_saved_pos(const char *name, int *x, int *y);
void wm_save_positions(void);
void wm_focus(window *win);
window *wm_focused_window(void);
void wm_sync_menubar(menubar *mb);
void wm_draw_all(void);

// lazy redraw
void wm_invalidate(window *win);     /* redraw this window next frame */
void wm_invalidate_all(void);        /* redraw the whole screen next frame */
void wm_invalidate_app(window *win); /* all windows of win's app */
void wm_frame_begin(void);

enum { WM_FRAME_NONE, WM_FRAME_PART, WM_FRAME_FULL };
int wm_compose(menubar *mb, int *y0, int *y1);
bool wm_debug_reference(menubar *mb); /* tests */
extern uint32_t g_wm_frames[3];
void wm_update_all(void);

bool wm_is_registered(const window *win);
void wm_close(window *win);
void wm_close_loose(void);
void wm_ask_save(window *win, bool (*save)(window *win));
void wm_set_unsaved(window *win, bool unsaved);

int wm_unsaved_titles(char *out, int n);
menu *window_add_menu(window *win, const char *title);

void wm_set_overlay(void (*fn)(void *user), void *user);
void wm_clear_overlay(void *user);
void window_draw(window *win);
bool window_update(window *win);
void window_resize(window *win);
void window_dragged(window *win);
void wm_shade(window *win, bool shaded);
void wm_zoom(window *win);

void wm_taskbar_label(window *win, char *out, int sz);

#endif
