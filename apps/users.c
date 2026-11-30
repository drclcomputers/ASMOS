// Copyright (c) 2026 @drclcomputers. All rights reserved.
//
// This work is licensed under the terms of the MIT license.
// For a copy, see <https://opensource.org/licenses/MIT>.

/* Users (os/users.h): who can log on, their passwords and pictures, who is
 * an administrator. Opened from Settings > System, not the Apps menu. An
 * administrator changes anyone; the others only their own password and
 * picture. Every change is saved at once. */

#include "os/users.h"
#include "drivers/gpu.h"
#include "lib/image.h"
#include "os/api.h"
#include "ui/uifont.h"

#define PIC 32

typedef struct {
    window *win;
    control *list, *admin, *status, *pic;
    control *b_add, *b_remove, *b_rename, *b_pw, *b_pic;
    uint8_t pix[PIC * PIC];
    int pix_for;
    bool pix_ok;
} usersapp_t;

app_descriptor users_app;

static usersapp_t *me(control *c) { return c ? c->win->userdata : NULL; }

static int picked(usersapp_t *s) { return list_sel(s->list) - 1; }

static void status(usersapp_t *s, const char *t, bool bad) {
    ctl_set_text(s->status, t ? t : "");
    ctl_set_colors(s->status, bad ? RED : DARK_GRAY, 0xFF);
}

// the picture
static void load_pic(usersapp_t *s, int i) {
    s->pix_for = i;
    s->pix_ok = false;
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
        s->pix_ok = image_decode(b, n, s->pix, PIC, PIC, PIC, &t) == NULL;
    }
    fs_close(&f);
    kfree(b);
}

static void paint_pic(control *c, int x, int y, int w, int h) {
    usersapp_t *s = me(c);
    fill_rect(x, y, w, h, LIGHT_GRAY);
    if (!s)
        return;
    if (s->pix_for != picked(s))
        load_pic(s, picked(s));
    if (s->pix_ok)
        draw_pixels(x + (w - PIC) / 2, y + (h - PIC) / 2, PIC, PIC, s->pix,
                    PIC);
    else
        draw_string(x + (w - text_width("None", UI_FONT_SMALL)) / 2,
                    y + h / 2 - 3, "None", DARK_GRAY, UI_FONT_SMALL);
}

// the list
static void enable(usersapp_t *s) {
    int i = picked(s);
    bool admin = users_is_admin(), mine = i == users_current();
    const user_t *u = users_get(i);
    ctl_enable(s->b_add, admin);
    ctl_enable(s->b_remove, admin && i > 0 && !mine);
    ctl_enable(s->b_rename, admin && u);
    ctl_enable(s->b_pw, u && (admin || mine));
    ctl_enable(s->b_pic, u && (admin || mine));
    ctl_enable(s->admin, admin && i > 0 && !mine);
    ctl_set_value(s->admin, u && u->admin);
    s->pix_for = -2; /* (the picture again) */
    wm_invalidate(s->win);
}

static void fill(usersapp_t *s, int sel) {
    list_clear(s->list);
    list_add(s->list, "User\tKind\tPassword");
    for (int i = 0; i < users_count(); i++) {
        const user_t *u = users_get(i);
        char t[64];
        snprintf(t, sizeof(t), "%s%s\t%s\t%s", u->name,
                 i == users_current() ? " (you)" : "",
                 u->admin ? "Admin" : "User", u->hash[0] ? "Yes" : "No");
        list_add(s->list, t);
    }
    if (sel < 0 || sel >= users_count())
        sel = users_current() >= 0 ? users_current() : 0;
    list_set_sel(s->list, sel + 1);
    enable(s);
}

static void on_list(control *c, int ev) {
    usersapp_t *s = me(c);
    if (s && (ev == EV_CHANGE || ev == EV_CLICK)) {
        if (list_sel(c) < 1)
            list_set_sel(c, 1);
        enable(s);
    }
}

static void on_admin(control *c, int ev) {
    usersapp_t *s = me(c);
    if (!s || ev != EV_CHANGE)
        return;
    int i = picked(s);
    const char *e = users_set_admin(i, ctl_value(c) != 0);
    status(s, e ? e : "Saved.", e != NULL);
    fill(s, i);
}

// the forms: Add, Password, Rename
enum { F_ADD, F_PASSWORD, F_RENAME };

typedef struct {
    window *win;
    usersapp_t *app;
    int kind, user;
    control *name, *old, *pw, *pw2, *admin, *msg;
} form_t;

static void form_cancel(control *b, int ev) {
    (void)ev;
    dlg_form_close(((form_t *)b->user)->win);
}

static void form_ok(control *b, int ev) {
    (void)ev;
    form_t *f = b->user;
    const char *e = NULL;
    int sel = f->user;
    if (f->pw && strcmp(ctl_text(f->pw), ctl_text(f->pw2)))
        e = "The two passwords are not the same.";
    else if (f->old && !users_check(f->user, ctl_text(f->old)))
        e = "The old password is not right.";
    else if (f->kind == F_ADD) {
        e = users_add(ctl_text(f->name), ctl_text(f->pw),
                      ctl_value(f->admin) != 0);
        sel = users_count() - 1;
    } else if (f->kind == F_PASSWORD)
        e = users_set_password(f->user, ctl_text(f->pw));
    else
        e = users_rename(f->user, ctl_text(f->name));
    if (e) {
        ctl_set_text(f->msg, e);
        return;
    }
    usersapp_t *s = f->app;
    dlg_form_close(f->win);
    fill(s, sel);
    status(s, "Saved.", false);
}

static control *row(window *w, int y, const char *label, uint32_t style,
                    const char *text, int max) {
    ctl_label(w, 8, y + 2, 66, 10, label, 0);
    return ctl_edit(w, 78, y, 138, 12, text, max, style, NULL);
}

static void open_form(usersapp_t *s, int kind) {
    int i = picked(s);
    const user_t *u = users_get(i);
    if (kind != F_ADD && !u)
        return;
    bool ask_old = kind == F_PASSWORD && i == users_current() && u->hash[0];
    static const char *const TITLE[3] = {"Add a User", "Password", "Rename"};
    int rows = kind == F_ADD ? 3 : kind == F_PASSWORD ? 2 + ask_old : 1;
    int h = 46 + rows * 15 + (kind == F_ADD ? 13 : 0);
    window *w = dlg_form(s->win, TITLE[kind], 226, h, sizeof(form_t));
    if (!w)
        return;
    form_t *f = dlg_form_state(w);
    f->win = w;
    f->app = s;
    f->kind = kind;
    f->user = i;
    int y = 6;
    if (kind != F_PASSWORD) {
        f->name = row(w, y, "Name:", 0, kind == F_RENAME ? u->name : "",
                      USER_NAME_MAX);
        y += 15;
    }
    if (ask_old) {
        f->old = row(w, y, "Old password:", ES_PASSWORD, "", 31);
        y += 15;
    }
    if (kind != F_RENAME) {
        f->pw = row(w, y,
                    kind == F_ADD ? "Password:" : "New password:", ES_PASSWORD,
                    "", 31);
        ctl_set_tooltip(f->pw, "Empty: no password");
        y += 15;
        f->pw2 = row(w, y, "Again:", ES_PASSWORD, "", 31);
        y += 15;
    }
    if (kind == F_ADD) {
        f->admin = ctl_check(w, 8, y, 200, "Administrator", false, NULL);
        ctl_set_tooltip(f->admin, "Can add users and change the screen and "
                                  "start-up settings");
        y += 13;
    }
    f->msg = ctl_label(w, 8, y + 2, 210, 10, "", 0);
    ctl_set_colors(f->msg, RED, 0xFF);
    control *ok = ctl_button(w, 108, y + 10, 52, 13, "OK", 1, form_ok);
    control *ca = ctl_button(w, 164, y + 10, 52, 13, "Cancel", 2, form_cancel);
    ok->user = ca->user = f;
    ctl_style_add(ok, CS_DEFAULT);
    ctl_style_add(ca, CS_CANCEL);
    ctl_focus(f->name ? f->name : f->old ? f->old : f->pw);
}

// the buttons
static void picture_picked(void *user, const char *path) {
    usersapp_t *s = user;
    if (!path)
        return;
    int i = picked(s);
    const char *e = users_set_picture(i, path);
    status(s, e ? e : "Saved.", e != NULL);
    s->pix_for = -2;
    wm_invalidate(s->win);
}

static void picture_choice(void *user, int choice) {
    usersapp_t *s = user;
    if (choice == 0) {
        dlg_open_file(s->win, "Picture", "/", "BMP,GIF,JPG,JPEG",
                      picture_picked, s);
    } else if (choice == 1) {
        const char *e = users_set_picture(picked(s), NULL);
        status(s, e ? e : "Saved.", e != NULL);
        s->pix_for = -2;
        wm_invalidate(s->win);
    }
}

static void remove_yes(void *user, bool yes) {
    usersapp_t *s = user;
    if (!yes)
        return;
    const char *e = users_remove(picked(s));
    status(s, e ? e : "Removed.", e != NULL);
    fill(s, 0);
}

static void on_button(control *c, int ev) {
    usersapp_t *s = me(c);
    if (!s || ev != EV_CLICK)
        return;
    status(s, NULL, false);
    const user_t *u = users_get(picked(s));
    switch (c->id) {
    case 0:
        open_form(s, F_ADD);
        break;
    case 1: {
        if (!u)
            break;
        static char q[96];
        snprintf(q, sizeof(q),
                 "Remove %s?\n\nTheir desktop and settings go too.", u->name);
        dlg_confirm(s->win, "Remove", q, remove_yes, s);
        break;
    }
    case 2:
        open_form(s, F_RENAME);
        break;
    case 3:
        open_form(s, F_PASSWORD);
        break;
    case 4: {
        static const char *const B[3] = {"Pick...", "None", "Cancel"};
        dlg_ask(s->win, "Picture",
                "A small picture (BMP, GIF or JPEG) for the"
                "login screen, or none.",
                B, 3, picture_choice, s);
        break;
    }
    case 5:
        os_quit_app_by_state(s);
        break;
    }
}

static void users_init_app(void *state) {
    usersapp_t *s = state;
    s->win = app_window(s, "Users", 24, 20, 262, 150, DARK_GRAY, 0);
    if (!s->win)
        return;
    window *w = s->win;
    s->list = ctl_list(w, 6, 6, 176, 88, LBS_HEADER, on_list);
    int cols[3] = {76, 38, 0};
    list_set_columns(s->list, cols, 3);
    s->pic = ctl_custom(w, 204, 6, 36, 36, paint_pic, NULL, CS_BORDER);
    static const char *const B[5] = {"Add...", "Remove", "Rename...",
                                     "Password...", "Picture..."};
    control **bp[5] = {&s->b_add, &s->b_remove, &s->b_rename, &s->b_pw,
                       &s->b_pic};
    for (int k = 0; k < 5; k++)
        *bp[k] = ctl_button(w, 188, 46 + k * 14, 68, 13, B[k], k, on_button);
    s->admin = ctl_check(w, 6, 98, 160, "Administrator", false, on_admin);
    ctl_set_tooltip(s->admin, "Can add users and change the screen and "
                              "start-up settings");
    s->status = ctl_label(w, 6, 114, 190, 10, "", 0);
    control *cl = ctl_button(w, 203, 117, 52, 13, "Close", 5, on_button);
    ctl_style_add(cl, CS_DEFAULT);
    if (!users_is_admin())
        status(s, "Only an administrator adds users.", false);
    fill(s, users_current());
}

app_descriptor users_app = {
    .name = "Users",
    .state_size = sizeof(usersapp_t),
    .init = users_init_app,
    .single_instance = true,
};
