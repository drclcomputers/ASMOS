/* users (os/users.h): profiles, the login screen, Log Off and Sleep, what
 * only an administrator changes, the 12-hour clock */
#include "fs/install.h"
#include "lib/bmp.h"
#include "os/users.h"
#include "scen.h"
#include "shell/cli.h"
#include "ui/desktop_fs.h"
#include "ui/effects.h"
#include "ui/fileops.h"
#include "ui/login.h"
#include "ui/uifont.h"

static control *find(window *w, ctl_type t, const char *text) {
    for (control *c = w ? w->controls : NULL; c; c = c->next)
        if (c->type == t && (!text || (c->text && strstr(c->text, text))))
            return c;
    return NULL;
}

static window *desk(void) {
    for (int i = 0; i < win_count; i++)
        if (win_stack[i]->pinned_bottom)
            return win_stack[i];
    return NULL;
}

static bool run_menu(window *w, const char *prefix) {
    for (int m = 0; w && m < w->win_menu_count; m++)
        for (int k = 0; k < w->win_menus[m].item_count; k++) {
            menu_item *it = &w->win_menus[m].items[k];
            if (it->label && !strncmp(it->label, prefix, strlen(prefix))) {
                menu_item_run(it);
                return true;
            }
        }
    return false;
}

static bool file_has(const char *path, const char *what) {
    static char b[2048];
    fat_file_t f;
    if (!fs_open(path, &f))
        return false;
    int n = fs_read(&f, b, sizeof(b) - 1);
    fs_close(&f);
    b[n > 0 ? n : 0] = 0;
    return strstr(b, what) != NULL;
}

static uint8_t disk_wall(const char *path) {
    os_config_t c;
    fat_file_t f;
    memset(&c, 0, sizeof(c));
    if (fs_open(path, &f)) {
        fs_read(&f, &c, sizeof(c));
        fs_close(&f);
    }
    return c.wallpaper_main_color;
}

/* the dialog in front: its "OK" */
static void press_ok(void) {
    window *w = wm_focused_window();
    control *ok = find(w, CTL_BUTTON, "OK");
    if (ok)
        sim_click(ok->ax + 4, ok->ay + 4);
    sim_frames(2);
}

extern int running_app_count;

/* the login screen's animations over (when they are on) */
static void login_settle(void) {
    for (int i = 0; i < 120 && login_animating(); i++)
        sim_frames(1);
}
extern void wm_close(window *);

static int users(void);
int scen_users(const char *name) {
    if (!strcmp(name, "users"))
        return users();
    return -1;
}

static int users(void) {
    int fails = 0;
    char b[300];
    dir_entry_t de;

    /* no USERS.INI: one administrator, no questions */
    fs_delete(USERS_FILE);
    users_init();
    T("no USERS.INI: one user, Admin, an administrator",
      users_count() == 1 && !strcmp(users_get(0)->name, "Admin") &&
          users_get(0)->admin);
    T("... no login screen at start-up", !users_needs_login());
    T("... /DESKTOP, /PREFS, /DOWNLOADS: his (no one logged on yet)",
      !strcmp(fs_profile(), "/USERS/Admin") &&
          fs_find("/USERS/Admin/DESKTOP", &de));
    users_log_on(0);
    T("logged on: /USERS/Admin, like everyone",
      users_current() == 0 && !strcmp(fs_profile(), "/USERS/Admin") &&
          users_is_admin());

    /* a second user, a password */
    g_cfg.wallpaper_main_color = RED;
    cfg_save();
    T("names: letters, digits, spaces",
      users_name_problem("Ann Lee") == NULL && users_name_problem("a/b") &&
          users_name_problem("") && users_name_problem(" x"));
    T("Bob added (a password, not an administrator)",
      users_add("Bob", "secret", false) == NULL && users_count() == 2);
    T("... in USERS.INI, the password not in it",
      file_has(USERS_FILE, "Bob|-|") && !file_has(USERS_FILE, "secret"));
    T("... his folder", fs_find("/USERS/Bob", &de));
    T("the same name again: no", users_add("BOB", "", false) != NULL);
    T("two users: the login screen at start-up", users_needs_login());
    T("the password checked", users_check(1, "secret") &&
                                  !users_check(1, "Secret") &&
                                  !users_check(1, ""));

    /* a picture for Bob: a small BMP, copied into his folder */
    {
        static uint8_t px[24 * 24];
        static uint8_t pal[16][3];
        gpu_palette(pal, 16);
        for (int y = 0; y < 24; y++)
            for (int x = 0; x < 24; x++)
                px[y * 24 + x] = (uint8_t)((x / 6 + y / 6) % 2 ? YELLOW : BLUE);
        const char *e = bmp_save("/FACE.BMP", px, 24, 24, 24,
                                 (const uint8_t (*)[3])pal, 16);
        T("Bob's picture", !e && users_set_picture(1, "/FACE.BMP") == NULL &&
                               users_has_picture(1) &&
                               fs_find("/USERS/Bob/PICTURE.BMP", &de));
        T("... a big file: no",
          users_set_picture(1, "/KERNEL.SYS") != NULL || users_has_picture(1));
    }

    /* Log Off: the apps close, the login screen */
    sim_launch("FileF");
    sim_frames(4);
    T("Action > Log Off...", run_menu(desk(), "Log Off"));
    sim_frames(2);
    window *q = wm_focused_window();
    T("... asks first", q && !strcmp(q->title, "Log Off"));
    control *yes = find(q, CTL_BUTTON, "Yes");
    if (!yes)
        yes = find(q, CTL_BUTTON, "OK");
    if (yes)
        sim_click(yes->ax + 4, yes->ay + 4);
    sim_frames(6);
    login_settle();
    T("the login screen, the apps closed", login_active() && !login_locked() &&
                                               running_app_count == 0 &&
                                               users_current() < 0);
    sim_shot("login");
    login_fill("Bob", "");
    sim_frames(2);
    {
        int sx = (SCREEN_WIDTH - 204) / 2 + 8,
            sy = (SCREEN_HEIGHT - 100) / 2 + 20;
        bool yel = false;
        for (int y = sy; y < sy + 32; y++)
            for (int x = sx; x < sx + 32; x++)
                yel |= BACKBUF[y * SCREEN_WIDTH + x] == YELLOW;
        T("the login screen: Bob's picture when his name is typed", yel);
    }
    sim_shot("login_pic");
    login_fill("Bob", "nope");
    login_submit();
    T("a wrong password: says so",
      login_active() && strstr(login_message(), "not right"));
    login_fill("Nobody", "");
    login_submit();
    T("no such user: says so", strstr(login_message(), "no user"));

    /* Bob types it */
    login_fill("Bob", "");
    sim_type("secret");
    sim_key(0x1C);
    sim_frames(3);
    login_settle();
    T("Bob logged on (typed, Enter)", !login_active() && users_current() == 1 &&
                                          !strcmp(fs_profile(), "/USERS/Bob"));
    T("... his own wallpaper (the defaults), not Admin's",
      g_cfg.wallpaper_main_color != RED);
    T("... his own desktop: /USERS/Bob/DESKTOP",
      fs_find("/USERS/Bob/DESKTOP", &de) && (de.attr & ATTR_DIRECTORY));
    fat_file_t f;
    if (fs_create("/DESKTOP/BOB.TXT", &f))
        fs_close(&f);
    T("... a file on it is in his folder",
      fs_find("/USERS/Bob/DESKTOP/BOB.TXT", &de));
    fs_set_profile("/USERS/Admin");
    T("... not on Admin's", !fs_find("/DESKTOP/BOB.TXT", &de));
    fs_set_profile("/USERS/Bob");
    app_prefs_set("UTEST", "k", "bob");
    T("... his app settings: /USERS/Bob/PREFS",
      fs_find("/USERS/Bob/PREFS/UTEST.INI", &de));
    /* FileF's Desk: his desktop's folder */
    sim_launch("FILEF");
    sim_frames(3);
    window *fw = wm_focused_window();
    control *deskb = NULL, *pathc = NULL;
    for (control *c = fw ? fw->controls : NULL; c; c = c->next) {
        if (c->type == CTL_BUTTON && c->text && !strcmp(c->text, "Desk"))
            deskb = c;
        if (c->type == CTL_EDIT && !pathc)
            pathc = c;
    }
    if (deskb) {
        sim_click(deskb->ax + 4, deskb->ay + 4);
        sim_frames(3);
    }
    snprintf(b, sizeof b, "    FileF at '%s'\n", pathc ? ctl_text(pathc) : "-");
    wr(1, b);
    T("FileF's Desk: /HDA/USERS/Bob/DESKTOP",
      pathc && !strcasecmp(ctl_text(pathc), "/HDA/USERS/Bob/DESKTOP"));
    if (fw)
        wm_close(fw);
    sim_frames(3);

    /* his settings: his USER.CFG; the computer's stay */
    g_cfg.wallpaper_main_color = GREEN;
    T("Bob saves", cfg_save());
    T("... USER.CFG has his wallpaper",
      disk_wall("/USERS/Bob/USER.CFG") == GREEN);
    T("... ASMOS.CFG keeps Admin's", disk_wall("/ASMOS.CFG") == RED);

    /* not an administrator: the start-up and screen settings are locked */
    T("Bob is not an administrator", !users_is_admin());
    sim_launch("Settings");
    sim_frames(3);
    window *sw = wm_focused_window();
    control *tabs = find(sw, CTL_TABS, NULL);
    ctl_set_value(tabs, 6);
    sim_frames(2);
    control *gui = find(sw, CTL_CHECK, "Start in the GUI");
    control *pg = find(sw, CTL_CHECK, "No app memory");
    control *fpu = find(sw, CTL_CHECK, "Emulate the maths");
    control *zoom = find(sw, CTL_CHECK, "Large display");
    control *ub = find(sw, CTL_BUTTON, "Users...");
    T("System: start-up, protection, maths chip, large display locked",
      gui && pg && fpu && zoom && !gui->enabled && !pg->enabled &&
          !fpu->enabled && !zoom->enabled);
    sim_frames(20);
    sim_shot("users_locked");
    ctl_set_value(tabs, 0);
    sim_frames(2);
    control *scr = NULL;
    int combos = 0;
    for (control *c = sw->controls; c; c = c->next)
        if (c->type == CTL_COMBO && combos++ == 0)
            scr = c;
    T("Display: the screen locked", scr && !scr->enabled);
    ctl_set_value(tabs, 6);
    sim_frames(2);
    T("System: Users...", ub && ub->enabled);
    sim_click(ub->ax + 4, ub->ay + 4);
    sim_frames(3);
    window *uw = wm_focused_window();
    T("... opens Users", uw && !strcmp(uw->title, "Users"));
    sim_frames(20);
    sim_shot("users_app");
    control *add = find(uw, CTL_BUTTON, "Add...");
    control *pw = find(uw, CTL_BUTTON, "Password...");
    T("... Bob can't add users, can change his password",
      add && !add->enabled && pw && pw->enabled);

    /* his password: the old one asked */
    sim_click(pw->ax + 4, pw->ay + 4);
    sim_frames(2);
    window *pf = wm_focused_window();
    T("Password: asks the old one", pf && find(pf, CTL_LABEL, "Old password"));
    control *e[3] = {NULL, NULL, NULL};
    int ne = 0;
    for (control *c = pf ? pf->controls : NULL; c; c = c->next)
        if (c->type == CTL_EDIT && ne < 3)
            e[ne++] = c;
    if (ne == 3) {
        ctl_set_text(e[0], "wrong");
        ctl_set_text(e[1], "new1");
        ctl_set_text(e[2], "new1");
        press_ok();
        T("... a wrong old one: stays, says so",
          wm_focused_window() == pf && find(pf, CTL_LABEL, "not right"));
        ctl_set_text(e[0], "secret");
        press_ok();
        T("... changed", users_check(1, "new1") && !users_check(1, "secret"));
    }

    /* Sleep: the screen saver, then only Bob gets back */
    T("Action > Sleep", run_menu(desk(), "Sleep"));
    sim_frames(40);
    sim_key(0x39);
    sim_frames(2);
    login_settle();
    T("after the saver: locked", login_locked());
    sim_shot("locked");
    login_fill("Admin", "nope");
    login_submit();
    T("a wrong password: still locked, the user can't be changed",
      login_locked() && strstr(login_message(), "not right") &&
          users_current() == 1);
    login_fill(NULL, "new1");
    sim_key(0x1C);
    sim_frames(2);
    login_settle();
    T("Bob's password: back, his windows still open",
      !login_active() && users_current() == 1 && wm_is_registered(uw));

    /* Log Off, Admin back: his wallpaper */
    run_menu(desk(), "Log Off");
    sim_frames(2);
    q = wm_focused_window();
    yes = find(q, CTL_BUTTON, "Yes");
    if (!yes)
        yes = find(q, CTL_BUTTON, "OK");
    if (yes)
        sim_click(yes->ax + 4, yes->ay + 4);
    sim_frames(6);
    login_settle();
    T("logged off: the computer's (Admin's) wallpaper behind",
      login_active() && g_cfg.wallpaper_main_color == RED);
    login_fill("admin", "");
    login_submit();
    sim_frames(2);
    login_settle();
    T("Admin back (any case), his wallpaper, his folder",
      users_current() == 0 && g_cfg.wallpaper_main_color == RED &&
          !strcmp(fs_profile(), "/USERS/Admin") && users_is_admin());
    T("... his settings in his USER.CFG too",
      fs_find("/USERS/Admin/USER.CFG", &de));

    /* the clock: 12 hours, the date's order */
    time_full_t t = {2026, 11, 28, 14, 5, 9};
    char tt[16];
    g_cfg.clock_12h = 0;
    cfg_time_text(&t, true, tt, sizeof(tt));
    T("24 hours: 14:05:09", !strcmp(tt, "14:05:09"));
    g_cfg.clock_12h = 1;
    cfg_time_text(&t, true, tt, sizeof(tt));
    T("12 hours: 2:05:09 PM", !strcmp(tt, "2:05:09 PM"));
    t.hours = 0;
    cfg_time_text(&t, false, tt, sizeof(tt));
    T("... midnight: 12:05 AM", !strcmp(tt, "12:05 AM"));
    char clk[MENUBAR_CLOCK_SZ];
    menubar_clock_text(clk);
    T("the menu bar's clock: AM/PM", strstr(clk, "M") != NULL);
    sim_frames(2);
    sim_shot("clock12");
    g_cfg.date_order = DATE_DMY;
    cfg_date_text(&t, tt, sizeof(tt));
    T("date 28/11/2026", !strcmp(tt, "28/11/2026"));
    g_cfg.date_order = DATE_MDY;
    cfg_date_text(&t, tt, sizeof(tt));
    T("date 11/28/2026", !strcmp(tt, "11/28/2026"));
    g_cfg.date_order = DATE_YMD;
    cfg_date_text(&t, tt, sizeof(tt));
    T("date 2026-11-28", !strcmp(tt, "2026-11-28"));
    sim_launch("Settings");
    sim_frames(3);
    window *cw = wm_focused_window();
    ctl_set_value(find(cw, CTL_TABS, NULL), 2);
    sim_frames(20);
    control *now = find(cw, CTL_LABEL, "Now:");
    T("Settings > Clock: the time as chosen", now && strstr(now->text, "M"));
    sim_shot("clocktab");
    T("... and the admin's System settings not locked",
      (ctl_set_value(find(cw, CTL_TABS, NULL), 6), sim_frames(2),
       find(cw, CTL_CHECK, "Start in the GUI")->enabled));
    g_cfg.clock_12h = 0;
    g_cfg.date_order = DATE_DMY;

    /* the animations: only when they are on */
    os_quit_all_apps();
    sim_frames(4);
    g_cfg.reduce_motion = 0;
    login_show(false);
    login_fade_in();
    sim_frames(12);
    T("animations on: the screen fades into the login", login_animating());
    sim_shot("logoff_fade");
    for (int i = 0; i < 40 && login_animating(); i++)
        sim_frames(1);
    login_fill("Admin", "");
    login_submit();
    sim_frames(5);
    T("... and the box zooms away", login_animating() && !login_active());
    sim_shot("login_zoom");
    login_settle();
    g_cfg.reduce_motion = 1;
    login_show(false);
    login_fade_in();
    T("animations off: none", !login_animating());
    login_submit();
    T("... the desktop at once", !login_active() && !login_animating());
    sim_frames(2);

    /* Restart and Shut Down: dissolve, then dots (animations on) */
    g_cfg.reduce_motion = 1;
    uint32_t t0 = pit_ticks;
    power_anim_run(true);
    uint32_t plain = pit_ticks - t0;
    sim_shot("restart_plain");
    g_cfg.reduce_motion = 0;
    t0 = pit_ticks;
    power_anim_run(true);
    uint32_t anim = pit_ticks - t0;
    sim_shot("restart_anim");
    snprintf(b, sizeof b, "    (restart: %u ms plain, %u ms animated)\n",
             (unsigned)plain, (unsigned)anim);
    wr(1, b);
    {
        bool dots = false;
        for (int x = 0; x < SCREEN_WIDTH; x++)
            dots |= BACKBUF[(SCREEN_HEIGHT / 2 + 11) * SCREEN_WIDTH + x] ==
                    LIGHT_GREEN;
        T("animated restart: the dots under the text", dots);
    }
    fx_power_off();
    {
        bool black = true;
        for (int i = 0; i < SCREEN_WIDTH * SCREEN_HEIGHT; i++)
            black &= BACKBUF[i] == BLACK;
        T("shut down's last frame: black (the monitor off)", black);
    }
    g_cfg.reduce_motion = 1;
    wm_invalidate_all();
    sim_frames(2);

    /* Admin removes Bob: his folder goes */
    T("the first user stays", users_remove(0) != NULL);
    T("Bob removed, his folder too", users_remove(1) == NULL &&
                                         users_count() == 1 &&
                                         !fs_find("/USERS/Bob", &de));
    T("one user, no password: no login screen", !users_needs_login());
    return fails;
}

/* the limits: 64 windows, 96 apps running, a long Apps group (scrolls) */
static int limits(void) {
    int fails = 0;
    char b[300];
    dir_entry_t de;

    /* a group of 40 apps: one menu, scrolled */
    fs_mkdir("/APPS/Many");
    for (int i = 0; i < 40; i++) {
        char p[64], t[48];
        snprintf(p, sizeof p, "/APPS/Many/A%02d.LNK", i);
        snprintf(t, sizeof t, "TEditor\nApp %02d\n", i);
        fat_file_t f;
        if (fs_create(p, &f)) {
            fs_write(&f, t, (int)strlen(t));
            fs_close(&f);
        }
    }
    desktop_refresh_apps_menu();
    menu *apps = NULL;
    window *dw = NULL;
    for (int i = 0; i < win_count; i++)
        if (win_stack[i]->pinned_bottom)
            dw = win_stack[i];
    for (int m = 0; dw && m < dw->win_menu_count; m++)
        if (!strcmp(dw->win_menus[m].title, "Apps"))
            apps = &dw->win_menus[m];
    menu *many = NULL;
    int many_at = -1;
    for (int k = 0; apps && k < apps->item_count; k++)
        if (apps->items[k].sub && !strcmp(apps->items[k].label, "Many"))
            many = apps->items[k].sub, many_at = k;
    snprintf(b, sizeof b, "    (the group has %d)\n",
             many ? many->item_count : -1);
    wr(1, b);
    T("a group of 40: all 40 in it (16 was the most)",
      many && many->item_count == 40);
    wm_focus(dw);
    sim_frames(2);
    menubar *mb = &g_menubar;
    int ai = -1;
    for (int i = 0; i < mb->menu_count; i++)
        if (!strcmp(mb->menus[i].title, "Apps"))
            ai = i;
    if (ai >= 0 && many) {
        sim_click(mb->menus[ai].bar_x + 3, 3);
        sim_frames(1);
        int iy = MENUBAR_H + many_at * MENU_ITEM_H + 4;
        sim_move(mb->menus[ai].bar_x + 10, iy);
        sim_frames(2);
        sim_click(mb->menus[ai].bar_x + 10, iy);
        sim_frames(2);
        T("... its submenu open", mb->sub_item == many_at);
        sim_shot("limits_menu");
        /* the bottom row: the down arrow; rest the mouse on it */
        int rows = (SCREEN_HEIGHT - 2 - MENUBAR_H) / MENU_ITEM_H;
        int sx = mb->menus[ai].bar_x + 90;
        for (int i = 0; i < 2; i++) { /* (the submenu: from the menu bar) */
            sim_move(sx, MENUBAR_H + (rows - 1) * MENU_ITEM_H + 4);
            sim_frames(1);
        }
        int before = mb->sub_scroll;
        for (int i = 0; i < 60; i++)
            sim_frames(1);
        T("... resting on its bottom arrow scrolls it",
          mb->sub_scroll > before);
        sim_shot("limits_scrolled");
        snprintf(b, sizeof b, "    (scrolled to %d)\n", mb->sub_scroll);
        wr(1, b);
    }
    menubar_close_all(mb);
    sim_frames(2);

    /* the taskbar: a long title gives way to the app's name */
    {
        extern app_descriptor teditor_app;
        app_instance_t *ti = os_launch_app(&teditor_app);
        sim_frames(3);
        window *tw = ti ? *(window **)ti->state : NULL;
        static const char LONG[] =
            "Some very long article title - Wikipedia, the free encyclopedia";
        char lab[96];
        if (tw) {
            tw->title = LONG;
            tw->minimized = true;
            wm_invalidate_all();
            sim_frames(2);
            wm_taskbar_label(tw, lab, sizeof lab);
            snprintf(b, sizeof b, "    (taskbar: \"%s\")\n", lab);
            wr(1, b);
        }
        T("a long title minimized: the app's name on the taskbar",
          tw && !strcmp(lab, "TEditor"));
        T("... a quarter of the screen at most",
          tw && text_width(lab, UI_FONT_BOLD) + 8 <= SCREEN_WIDTH / 4);
        sim_move(6, SCREEN_HEIGHT - 4);
        for (int i = 0; i < 60; i++) /* (resting on it: the tooltip) */
            sim_frames(1);
        bool tip = false;
        for (int y = 0; y < SCREEN_HEIGHT; y++)
            for (int x = 0; x < SCREEN_WIDTH; x++)
                tip |= BACKBUF[y * SCREEN_WIDTH + x] == YELLOW;
        T("... resting on it: the full title as a tooltip", tip);
        sim_shot("taskbar_long");
        sim_move(SCREEN_WIDTH / 2, SCREEN_HEIGHT / 2);
        sim_frames(2);
        if (tw) {
            tw->title = "Notes";
            wm_taskbar_label(tw, lab, sizeof lab);
        }
        T("... a short one: its title", tw && !strcmp(lab, "Notes"));
        os_quit_all_apps();
        sim_frames(4);
    }

    /* apps: more than 48 running */
    extern app_descriptor teditor_app;
    int n = 0;
    for (int i = 0; i < 60; i++)
        if (os_launch_app(&teditor_app))
            n++;
    sim_frames(2);
    snprintf(b, sizeof b, "    (%d TEditors, %d running)\n", n,
             running_app_count);
    wr(1, b);
    T("60 TEditors at once (48 was the most)", n == 60);
    snprintf(b, sizeof b, "    (%d windows)\n", win_count);
    wr(1, b);
    T("... their windows: more than 32 at once", win_count > 60);
    os_quit_all_apps();
    sim_frames(4);
    T("... all closed", running_app_count == 0);
    (void)de;
    return fails;
}

int scen_limits(const char *name) {
    if (!strcmp(name, "limits"))
        return limits();
    return -1;
}

/* pictures for README.MD: the login screen, Users, the clock (staged) */
static int readme_users(void) {
    dir_entry_t de;
    fs_delete(USERS_FILE);
    users_init();
    users_log_on(0);
    g_cfg.reduce_motion = 1;
    if (users_find("Bob") < 0)
        users_add("Bob", "pw", false);
    /* a picture: a little face */
    static uint8_t px[32 * 32];
    static uint8_t pal[16][3];
    gpu_palette(pal, 16);
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 32; x++) {
            int dx = x - 16, dy = y - 16, r2 = dx * dx + dy * dy;
            uint8_t c = LIGHT_CYAN;
            if (r2 < 13 * 13)
                c = YELLOW;
            if ((dx == -5 || dx == 4) && dy >= -6 && dy <= -3)
                c = BLACK;
            if (dy >= 4 && dy <= 6 && dx >= -6 && dx <= 6 &&
                (dy == 6 || dx == -6 || dx == 6))
                c = BLACK;
            px[y * 32 + x] = c;
        }
    bmp_save("/FACE.BMP", px, 32, 32, 32, (const uint8_t (*)[3])pal, 16);
    users_set_picture(users_find("Bob"), "/FACE.BMP");
    (void)de;

    /* the login screen */
    login_show(false);
    login_fill("Bob", "pw");
    mouse.x = SCREEN_WIDTH / 2 + 70;
    mouse.y = SCREEN_HEIGHT / 2 + 60;
    sim_frames(3);
    sim_shot("rm_login");
    login_submit();
    sim_frames(3);
    for (int i = 0; i < 40 && login_animating(); i++)
        sim_frames(1);
    g_cfg.reduce_motion = 1; /* (Bob's defaults: animations on) */

    /* Settings > Clock, 12 hours */
    g_cfg.clock_12h = 1;
    g_cfg.date_order = DATE_MDY;
    sim_launch("Settings");
    sim_frames(3);
    window *sw = wm_focused_window();
    for (control *c = sw->controls; c; c = c->next)
        if (c->type == CTL_TABS)
            ctl_set_value(c, 2);
    sw->x = 40;
    sw->y = 30;
    wm_invalidate_all();
    mouse.x = 420;
    mouse.y = 330;
    sim_frames(4);
    sim_shot("rm_clock");

    /* Users, over Settings > System */
    for (control *c = sw->controls; c; c = c->next)
        if (c->type == CTL_TABS)
            ctl_set_value(c, 6);
    sim_frames(2);
    sim_launch("Users");
    sim_frames(3);
    window *uw = wm_focused_window();
    uw->x = 200;
    uw->y = 120;
    wm_invalidate_all();
    mouse.x = 520;
    mouse.y = 330;
    sim_frames(4);
    sim_shot("rm_users");
    os_quit_all_apps();
    sim_frames(4);

    /* the taskbar: a minimized page, its tooltip */
    extern app_descriptor teditor_app;
    app_instance_t *ti = os_launch_app(&teditor_app);
    sim_frames(3);
    window *tw = ti ? *(window **)ti->state : NULL;
    if (tw) {
        tw->title = "Retrocomputing - Wikipedia, the free encyclopedia";
        tw->minimized = true;
    }
    sim_launch("Calculator");
    sim_frames(3);
    window *cw = wm_focused_window();
    cw->x = 380;
    cw->y = 60;
    wm_invalidate_all();
    sim_move(8, SCREEN_HEIGHT - 4);
    for (int i = 0; i < 60; i++)
        sim_frames(1);
    sim_shot("rm_taskbar");
    os_quit_all_apps();
    sim_frames(4);
    g_cfg.clock_12h = 0;
    g_cfg.date_order = DATE_DMY;

    /* the Apps menu: a group open, a few windows behind */
    sim_launch("Calendar");
    sim_frames(3);
    window *kw = wm_focused_window();
    kw->x = 400;
    kw->y = 170;
    fo_open(NULL, "/APPS");
    sim_frames(3);
    window *fw = wm_focused_window();
    fw->x = 230;
    fw->y = 24;
    wm_invalidate_all();
    sim_frames(2);
    menubar *mb = &g_menubar;
    for (int i = 0; i < mb->menu_count; i++)
        if (!strcmp(mb->menus[i].title, "Apps")) {
            sim_click(mb->menus[i].bar_x + 3, 3);
            sim_frames(2);
            int iy = MENUBAR_H + 4;
            sim_move(mb->menus[i].bar_x + 12, iy);
            sim_frames(2);
            sim_click(mb->menus[i].bar_x + 12, iy);
            sim_frames(2);
            sim_move(mb->menus[i].bar_x + 110, iy + MENU_ITEM_H * 2);
            sim_frames(3);
            break;
        }
    sim_shot("rm_apps");
    menubar_close_all(mb);
    os_quit_all_apps();
    sim_frames(4);
    g_cfg.date_order = DATE_DMY;
    return 0;
}

int scen_readme_users(const char *name) {
    if (!strcmp(name, "readmeusers"))
        return readme_users();
    return -1;
}

/* disks and partitions: four IDE disks; primary, Linux and logical
 * partitions; HDA..HDH in order */
static void put32le(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)v, p[1] = (uint8_t)(v >> 8), p[2] = (uint8_t)(v >> 16),
    p[3] = (uint8_t)(v >> 24);
}
static void entry(uint8_t *e, uint8_t type, uint32_t lba, uint32_t len) {
    memset(e, 0, 16);
    e[4] = type;
    put32le(e + 8, lba);
    put32le(e + 12, len);
}

static bool write_file(const char *path, const char *text) {
    fat_file_t f;
    if (!fs_create(path, &f))
        return false;
    int n = fs_write(&f, text, (int)strlen(text));
    fs_close(&f);
    return n == (int)strlen(text);
}

static bool file_is(const char *path, const char *text) {
    static char b[128];
    fat_file_t f;
    if (!fs_open(path, &f))
        return false;
    int n = fs_read(&f, b, sizeof b - 1);
    fs_close(&f);
    b[n > 0 ? n : 0] = 0;
    return !strcmp(b, text);
}

static int volumes(void) {
    int fails = 0;
    char b[300];
    extern void sim_disk_blank(int u, uint32_t n, const char *model);
    static uint8_t s[512];
    /* disk 2: P1 FAT 10 MB, P2 Linux, P3 extended: two logical drives */
    sim_disk_blank(1, 131072, "SIM DISK B");
    memset(s, 0, 512);
    entry(s + 0x1BE, 0x06, 63, 20480);
    entry(s + 0x1CE, 0x83, 20543, 10240);
    uint32_t ext = 30783;
    entry(s + 0x1DE, 0x05, ext, 131072 - ext);
    s[510] = 0x55, s[511] = 0xAA;
    ata_write_sector(1, 0, s);
    memset(s, 0, 512); /* the first EBR: a logical drive, then the next */
    entry(s + 0x1BE, 0x06, 63, 20480);
    entry(s + 0x1CE, 0x05, 20543, 20480 + 63);
    s[510] = 0x55, s[511] = 0xAA;
    ata_write_sector(1, ext, s);
    memset(s, 0, 512);
    entry(s + 0x1BE, 0x06, 63, 20480);
    s[510] = 0x55, s[511] = 0xAA;
    ata_write_sector(1, ext + 20543, s);
    /* disk 3: one partition (as Setup or Format Disk make it); disk 4 blank */
    sim_disk_blank(2, 40960, "SIM DISK C");
    sim_disk_blank(3, 20480, "SIM DISK D");
    T("disk 3: erased, one volume", inst_erase(2, NULL, NULL) == NULL);

    fs_part_t p[16];
    int np = fs_list_partitions(1, p, 16);
    snprintf(b, sizeof b, "    disk 2: %d partitions\n", np);
    wr(1, b);
    T("disk 2: P1, Linux, two logical (the extended one left out)",
      np == 4 && p[0].type == 0x06 && p[1].type == 0x83 && !p[1].logical &&
          p[2].logical && p[3].logical && p[2].lba == ext + 63 &&
          p[3].lba == ext + 20543 + 63);
    T("... its types named", !strcmp(fs_part_type_name(0x83), "Linux") &&
                                 !strcmp(fs_part_type_name(0x06), "FAT16"));
    for (int i = 0; i < np; i++)
        if (fs_part_is_fat(p[i].type))
            T("... a FAT partition formatted (logical too)",
              inst_format_volume(1, p[i].lba, p[i].sectors, NULL, NULL, NULL) ==
                  NULL);
    T("a blank disk: no partitions", fs_list_partitions(3, p, 16) == 0);

    fs_rescan_volumes();
    uint8_t u;
    uint32_t lba;
    T("HDA: disk 1 (ASMOS's)", fs_hd_where(DRIVE_HDA, &u, &lba, NULL) &&
                                   u == 0 && fs_drive_mounted(DRIVE_HDA));
    T("HDB: disk 2's first partition",
      fs_hd_where(DRIVE_HDB, &u, &lba, NULL) && u == 1 && lba == 63);
    T("HDC, HDD: its logical drives",
      fs_hd_where(DRIVE_HDC, &u, &lba, NULL) && u == 1 && lba == ext + 63 &&
          fs_hd_where(DRIVE_HDD, &u, &lba, NULL) && u == 1 &&
          lba == ext + 20543 + 63);
    T("HDE: disk 3's", fs_hd_where(DRIVE_HDE, &u, NULL, NULL) && u == 2);
    T("no HDF (Linux and the blank disk: none)",
      !fs_hd_where(DRIVE_HDF, NULL, NULL, NULL) &&
          !fs_drive_mounted(DRIVE_HDF));
    T("all mounted",
      fs_drive_mounted(DRIVE_HDB) && fs_drive_mounted(DRIVE_HDC) &&
          fs_drive_mounted(DRIVE_HDD) && fs_drive_mounted(DRIVE_HDE));
    np = fs_list_partitions(1, p, 16);
    T("the partitions know their volumes",
      np == 4 && p[0].drive == DRIVE_HDB && p[1].drive == DRIVE_COUNT &&
          p[2].drive == DRIVE_HDC && p[3].drive == DRIVE_HDD);

    /* each one its own: a file on each, read back */
    static const char *const V[5] = {"/HDA", "/HDB", "/HDC", "/HDD", "/HDE"};
    bool ok = true;
    for (int i = 0; i < 5; i++) {
        char path[32], text[32];
        snprintf(path, sizeof path, "%s/WHO.TXT", V[i]);
        snprintf(text, sizeof text, "I am %s", V[i] + 1);
        ok &= write_file(path, text);
    }
    for (int i = 0; i < 5; i++) {
        char path[32], text[32];
        snprintf(path, sizeof path, "%s/WHO.TXT", V[i]);
        snprintf(text, sizeof text, "I am %s", V[i] + 1);
        ok &= file_is(path, text);
    }
    T("a file on each volume: each its own", ok);
    T("the Linux partition untouched", ({
          static uint8_t z[512];
          bool zero = ata_read_sector(1, 20543, z);
          for (int i = 0; i < 512; i++)
              zero &= z[i] == 0;
          zero;
      }));

    /* again from scratch (as at start-up): the same names */
    fs_mount();
    T("mounted again: the same names, the files there",
      file_is("/HDC/WHO.TXT", "I am HDC") &&
          file_is("/HDE/WHO.TXT", "I am HDE") &&
          file_is("/HDB/WHO.TXT", "I am HDB"));

    /* the desktop: an icon for each; FileF's drives */
    desktop_fs_reload();
    int icons = 0;
    for (int i = 0; i < desktop_fs_count(); i++)
        icons += desktop_fs_items()[i].kind == DESKTOP_ITEM_HDD;
    T("the desktop: HDB..HDE", icons == 4);
    sim_launch("FILEF");
    sim_frames(3);
    window *fw = wm_focused_window();
    extern void ff_open_dir_pub(int, const char *);
    ff_open_dir_pub(0, "/");
    sim_frames(3);
    sim_shot("volumes_filef");

    /* sys: a logical drive can't start ASMOS */
    static char o[512];
    o[0] = 0;
    cli_execute_command("sys hdc", o, sizeof o);
    T("sys hdc: a logical drive, refused", strstr(o, "logical") != NULL);
    (void)fw;
    return fails;
}

int scen_volumes(const char *name) {
    if (!strcmp(name, "volumes"))
        return volumes();
    return -1;
}
