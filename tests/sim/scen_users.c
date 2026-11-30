/* users (os/users.h): profiles, the login screen, Log Off and Sleep, what
 * only an administrator changes, the 12-hour clock */
#include "lib/bmp.h"
#include "os/users.h"
#include "scen.h"
#include "ui/login.h"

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

    /* an older ASMOS: no USERS.INI, one administrator, no questions */
    fs_delete(USERS_FILE);
    users_init();
    T("no USERS.INI: one user, Admin, an administrator",
      users_count() == 1 && !strcmp(users_get(0)->name, "Admin") &&
          users_get(0)->admin);
    T("... no login screen at start-up", !users_needs_login());
    users_log_on(0);
    T("logged on: the real /DESKTOP and /PREFS",
      users_current() == 0 && !fs_profile()[0] && users_is_admin());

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
    fs_set_profile("");
    T("... not on Admin's", !fs_find("/DESKTOP/BOB.TXT", &de));
    fs_set_profile("/USERS/Bob");
    app_prefs_set("UTEST", "k", "bob");
    T("... his app settings: /USERS/Bob/PREFS",
      fs_find("/USERS/Bob/PREFS/UTEST.INI", &de));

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
    T("logged off: the computer's (Admin's) wallpaper behind",
      login_active() && g_cfg.wallpaper_main_color == RED);
    login_fill("admin", "");
    login_submit();
    sim_frames(2);
    T("Admin back (any case), his wallpaper, the real desktop",
      users_current() == 0 && g_cfg.wallpaper_main_color == RED &&
          !fs_profile()[0] && users_is_admin());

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

    /* Admin removes Bob: his folder goes */
    T("the first user stays", users_remove(0) != NULL);
    T("Bob removed, his folder too", users_remove(1) == NULL &&
                                         users_count() == 1 &&
                                         !fs_find("/USERS/Bob", &de));
    T("one user, no password: no login screen", !users_needs_login());
    return fails;
}
