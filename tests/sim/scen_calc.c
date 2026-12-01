/* Calculator: Standard (left to right), Scientific (precedence, brackets,
 * functions), Programmer (32 bits, bases, bit operators); View switches.
 * The desktop's picture (ui/wallpic.h): JPEG, GIF, BMP (RLE too), centred,
 * tiled, stretched; Settings' Picture window; kept in the settings */
#include "config/runtime_config.h"
#include "os/prefs.h"
#include "scen.h"
#include "ui/desktop.h"
#include "ui/wallpic.h"

typedef struct { /* the start of the app's state */
    window *win;
    control *lcd, *info;
} calc_head_t;

static window *s_w;

static const char *lcd(void) {
    calc_head_t *h = s_w ? (calc_head_t *)s_w->userdata : NULL;
    return h && h->lcd ? ctl_text(h->lcd) : "";
}

static control *button(const char *t) {
    control *r = NULL;
    for (control *c = s_w ? s_w->controls : NULL; c; c = c->next)
        if (c->type == CTL_BUTTON && c->text && !strcmp(c->text, t) &&
            c->visible)
            r = r ? r : c;
    return r;
}

static void click(const char *t) {
    control *c = button(t);
    if (c) {
        sim_click(c->ax + 4, c->ay + 4);
        sim_frames(1);
    }
}

/* typed, then what it shows */
static const char *calc(const char *keys) {
    sim_key(0x01); /* Esc: clear */
    sim_frames(1);
    sim_type(keys);
    sim_frames(2);
    return lcd();
}

static bool is(const char *keys, const char *want) {
    const char *got = calc(keys);
    if (strcmp(got, want)) {
        char b[120];
        snprintf(b, sizeof b, "    %s -> '%s', not '%s'\n", keys, got, want);
        wr(1, b);
        return false;
    }
    return true;
}

/* View > <mode> */
static void view(const char *mode) {
    for (int m = 0; s_w && m < s_w->win_menu_count; m++) {
        menu *mn = &s_w->win_menus[m];
        for (int i = 0; i < mn->item_count; i++)
            if (mn->items[i].label && strstr(mn->items[i].label, mode))
                menu_item_run(&mn->items[i]);
    }
    sim_frames(3);
}

static int calc_scen(void) {
    int fails = 0;
    char b[200];
    app_prefs_set_int("Calculator", "mode", 0);
    app_prefs_set_int("Calculator", "angle", 0);
    sim_launch("Calculator");
    sim_frames(4);
    s_w = wm_focused_window();
    T("Calculator: Standard", s_w && !strcmp(s_w->title, "Calculator") &&
                                  button("%") && !button("sin"));
    T("Standard: left to right (2+3*4 = 20)", is("2+3*4=", "20"));
    T("... 0.1+0.2 = 0.3", is("0.1+0.2=", "0.3"));
    T("... 1/3*3 = 1", is("1/3*3=", "1"));
    T("... 200+10% = 220", is("200+10%=", "220"));
    T("... 7/0: Error", is("7/0=", "Error"));
    T("... Esc clears it", is("", "0"));
    T("... an operator after one replaces it (5*-2 = 3)", is("5*-2=", "3"));
    sim_shot("calc_std");

    view("Scientific");
    s_w = wm_focused_window();
    T("View > Scientific: the functions",
      button("sin") && button("(") && s_w->w > 150);
    T("remembered", app_prefs_get_int("Calculator", "mode", 0) == 1);
    T("precedence: 2+3*4 = 14", is("2+3*4=", "14"));
    T("brackets: (2+3)*4 = 20", is("(2+3)*4=", "20"));
    T("... nested: 2*((1+2)*(3+1)) = 24", is("2*((1+2)*(3+1))=", "24"));
    T("... after a bracket, an operator: (1+2)*3 = 9", is("(1+2)*3=", "9"));
    T("x^y: 2^10 = 1024", is("2^10=", "1024"));
    T("... from the right: 2^3^2 = 512", is("2^3^2=", "512"));
    T("... (-2)^3 = -8", is("2", "2") && ({
                             click("+/-");
                             sim_type("^3=");
                             sim_frames(2);
                             !strcmp(lcd(), "-8");
                         }));
    T("big: 1e20", is("100000000000*1000000000=", "1e+20"));
    T("small: 1/8000000 = 1.25e-7", is("1/8000000=", "1.25e-7"));
    calc("30");
    click("sin");
    T("sin 30 = 0.5 (degrees)", !strcmp(lcd(), "0.5"));
    calc("180");
    click("sin");
    T("sin 180 = 0", !strcmp(lcd(), "0"));
    calc("90");
    click("tan");
    T("tan 90: Error", !strcmp(lcd(), "Error"));
    calc("1");
    click("Inv");
    T("Inv: asin, acos, atan", button("asin") && button("atan"));
    click("atan");
    T("atan 1 = 45", !strcmp(lcd(), "45"));
    calc("100");
    click("log");
    T("log 100 = 2", !strcmp(lcd(), "2"));
    calc("1");
    click("ln");
    T("ln 1 = 0", !strcmp(lcd(), "0"));
    calc("2");
    click("e^x");
    T("e^2 = 7.38905609893", !strcmp(lcd(), "7.38905609893"));
    calc("5");
    click("n!");
    T("5! = 120", !strcmp(lcd(), "120"));
    calc("2");
    click("sqrt");
    T("sqrt 2 = 1.41421356237", !strcmp(lcd(), "1.41421356237"));
    calc("");
    click("pi");
    T("pi = 3.14159265359", !strcmp(lcd(), "3.14159265359"));
    calc("27");
    click("Inv");
    click("y-rt");
    sim_type("3=");
    sim_frames(2);
    T("Inv x^y: the 3rd root of 27 = 3", !strcmp(lcd(), "3"));
    T("7 Mod 3 = 1", ({
          calc("7");
          click("Mod");
          sim_type("3=");
          sim_frames(2);
          !strcmp(lcd(), "1");
      }));
    click("Deg");
    T("Deg -> Rad", button("Rad") != NULL);
    calc("");
    click("pi");
    click("cos");
    T("cos pi = -1 (radians)", !strcmp(lcd(), "-1"));
    click("Rad");
    click("Grad");
    calc("2*(3+");
    sim_shot("calc_sci");

    view("Programmer");
    s_w = wm_focused_window();
    T("View > Programmer: bases, bits",
      button("Hex") && button("Xor") && button("Lsh"));
    T("Dec: 7/2 = 3 (whole)", is("7/2=", "3"));
    T("... -7/2 = -3", is("0-7/2=", "-3"));
    T("... 2147483647+1 wraps: -2147483648",
      is("2147483647+1=", "-2147483648"));
    click("Hex");
    T("Hex: ff & 0f = F", is("ff&0f=", "F"));
    T("... 1 Lsh 31 = 80000000", is("1<1f=", "80000000"));
    T("... A|5 = F", is("a|5=", "F"));
    T("... F Xor 3 = C", ({
          calc("F");
          click("Xor");
          sim_type("3=");
          sim_frames(2);
          !strcmp(lcd(), "C");
      }));
    calc("0");
    click("Not");
    T("Not 0 = FFFFFFFF", !strcmp(lcd(), "FFFFFFFF"));
    click("Dec");
    T("... in Dec: -1", !strcmp(lcd(), "-1"));
    calc("255");
    click("Bin");
    T("255 in Bin: 11111111", !strcmp(lcd(), "11111111"));
    click("Oct");
    T("... in Oct: 377", !strcmp(lcd(), "377"));
    T("Oct: 8 and 9 can't be typed", is("789", "7") && !button("9")->enabled);
    click("Hex");
    T("Hex: 8 digits at most", is("123456789", "12345678"));
    sim_shot("calc_prog");

    view("Standard");
    s_w = wm_focused_window();
    T("back to Standard: small again", s_w && s_w->w < 120 && !button("Hex"));
    sim_shot("calc_std2");
    return fails;
}

static uint8_t s_file[400000];

static bool put(const char *from, const char *to) {
    uint32_t n = 0;
    if (!load_file(from, s_file, sizeof s_file, &n))
        return false;
    fat_file_t f;
    if (!fs_create(to, &f))
        return false;
    bool ok = fs_write(&f, s_file, (int)n) == (int)n;
    fs_close(&f);
    return ok;
}

static uint8_t at(int x, int y) { return BACKBUF[y * SCREEN_WIDTH + x]; }

static void desk(void) {
    wm_invalidate_all();
    sim_frames(3);
}

static int wallpaper(void) {
    int fails = 0;
    char b[200];
    fs_mkdir("/HDA/PICS");
    T("the pictures", put(FIXDIR "web/PHOTO.JPG", "/HDA/PICS/PHOTO.JPG") &&
                          put(FIXDIR "web/BIG.JPG", "/HDA/PICS/BIG.JPG") &&
                          put(FIXDIR "web/LOGO.GIF", "/HDA/PICS/LOGO.GIF") &&
                          put(FIXDIR "bmp/R8.BMP", "/HDA/PICS/R8.BMP") &&
                          put(FIXDIR "bmp/PHOTO.BMP", "/HDA/PICS/PHOTO.BMP"));
    cli_execute_command("write /HDA/PICS/NOT.JPG not a picture", (char *)b,
                        sizeof b);
    cli_execute_command("write /HDA/PICS/NOTES.TXT notes", (char *)b, sizeof b);
    T("not a picture: why", wallpic_check("/HDA/PICS/NOT.JPG") != NULL);
    T("not there: why", wallpic_check("/HDA/PICS/NONE.JPG") != NULL);
    T("JPEG, GIF, BMP, RLE BMP: fine",
      !wallpic_check("/HDA/PICS/PHOTO.JPG") &&
          !wallpic_check("/HDA/PICS/LOGO.GIF") &&
          !wallpic_check("/HDA/PICS/PHOTO.BMP") &&
          !wallpic_check("/HDA/PICS/R8.BMP"));

    g_cfg.wallpaper_main_color = MAGENTA;
    g_cfg.wall_fit = WALL_FIT_CENTER;
    T("set: PHOTO.JPG", !wallpic_set("/HDA/PICS/PHOTO.JPG") &&
                            g_cfg.wallpaper_pattern == WALLPAPER_PICTURE);
    desk();
    int cx = SCREEN_WIDTH / 2, cy = SCREEN_HEIGHT / 2;
    T("centred: Color A around it, the picture in the middle",
      at(4, SCREEN_HEIGHT - 20) == MAGENTA && at(cx, cy) != MAGENTA);
    sim_shot("wall_center");
    g_cfg.wall_fit = WALL_FIT_TILE;
    desk();
    T("tiled: it repeats (96 wide)", at(10, 30) == at(10 + 96, 30) &&
                                         at(10, 30) == at(10, 30 + 64) &&
                                         at(4, SCREEN_HEIGHT - 20) != MAGENTA);
    sim_shot("wall_tile");
    T("bigger than the screen, centred: made to fit",
      !wallpic_set("/HDA/PICS/BIG.JPG"));
    g_cfg.wall_fit = WALL_FIT_CENTER;
    desk();
    sim_shot("wall_big");
    g_cfg.wall_fit = WALL_FIT_STRETCH;
    T("stretched: a small one fills the screen",
      !wallpic_set("/HDA/PICS/LOGO.GIF"));
    desk();
    T("... no Color A anywhere",
      at(1, 12) != MAGENTA &&
          at(SCREEN_WIDTH - 2, SCREEN_HEIGHT - 2) != MAGENTA);
    sim_shot("wall_stretch");
    g_cfg.wall_fit = WALL_FIT_CENTER;
    T("an RLE BMP (read from the disk)", !wallpic_set("/HDA/PICS/R8.BMP"));
    desk();
    T("... drawn", at(cx, cy) != MAGENTA);
    T("kept in the settings", ({
          os_config_t keep = g_cfg;
          g_cfg.wallpaper_pattern = 0;
          g_cfg.wall_picture[0] = 0;
          cfg_load();
          bool ok = g_cfg.wallpaper_pattern == WALLPAPER_PICTURE &&
                    !strcmp(g_cfg.wall_picture, "/HDA/PICS/R8.BMP");
          g_cfg = keep;
          ok;
      }));
    fs_delete("/HDA/PICS/R8.BMP");
    wallpic_forget();
    desk();
    T("deleted: Color A, nothing else", at(cx, cy) == MAGENTA);

    /* Settings > Display: Picture... */
    wallpic_set("/HDA/PICS/PHOTO.JPG");
    sim_launch("Settings");
    sim_frames(4);
    window *w = wm_focused_window();
    control *pb = NULL;
    for (control *c = w ? w->controls : NULL; c; c = c->next)
        if (c->type == CTL_BUTTON && c->text && !strcmp(c->text, "Picture..."))
            pb = c;
    T("Settings: Picture... (not Edit Pattern...)", pb != NULL);
    sim_shot("wall_settings");
    if (pb) {
        sim_click(pb->ax + 4, pb->ay + 4);
        sim_frames(3);
    }
    window *pw = wm_focused_window();
    T("... its window", pw && !strcmp(pw->title, "Desktop Picture"));
    control *nm = NULL;
    for (control *c = pw ? pw->controls : NULL; c; c = c->next)
        if (c->type == CTL_LABEL && c->text && !strcmp(c->text, "PHOTO.JPG"))
            nm = c;
    T("... the picture's name", nm != NULL);
    sim_shot("wall_picture");
    /* Browse...: where it is; JPEG, GIF and BMP files listed (four
     * extensions: "BMP,JPG,JPEG,GIF" all of it) */
    control *br = NULL;
    for (control *c = pw ? pw->controls : NULL; c; c = c->next)
        if (c->type == CTL_BUTTON && c->text && !strcmp(c->text, "Browse..."))
            br = c;
    if (br) {
        sim_click(br->ax + 4, br->ay + 4);
        sim_frames(3);
    }
    window *fw = wm_focused_window();
    bool gif = false, jpg = false, bmp = false, txt = false;
    for (control *c = fw ? fw->controls : NULL; c; c = c->next)
        if (c->type == CTL_LIST)
            for (int i = 0; i < list_count(c); i++) {
                const char *t = list_get(c, i);
                gif |= strstr(t, "LOGO.GIF") != NULL;
                jpg |= strstr(t, "PHOTO.JPG") != NULL;
                bmp |= strstr(t, "PHOTO.BMP") != NULL;
                txt |= strstr(t, ".TXT") != NULL;
            }
    T("Browse...: GIF, JPEG and BMP pictures listed", gif && jpg && bmp);
    T("... not other files", !txt);
    sim_shot("wall_browse");
    return fails;
}

/* Monitor: Options > Refresh speed, the one in use marked (as View in
 * Calculator), remembered */
static menu *speed_menu(window *w) {
    menu *sp = NULL;
    for (int m = 0; w && m < w->win_menu_count; m++)
        for (int i = 0; i < w->win_menus[m].item_count; i++)
            if (w->win_menus[m].items[i].sub &&
                !strcmp(w->win_menus[m].items[i].label, "Refresh speed"))
                sp = w->win_menus[m].items[i].sub;
    return sp;
}

static int monspeed(void) {
    int fails = 0;
    char b[200];
    extern int REFRESH_MS;
    sim_launch("MONITOR");
    sim_frames(3);
    window *w = wm_focused_window();
    menu *sp = speed_menu(w);
    T("Options > Refresh speed", sp && sp->item_count == 3);
    T("Normal marked at first", sp && !strcmp(sp->items[1].label, "* Normal") &&
                                    !strcmp(sp->items[2].label, "  Slow") &&
                                    REFRESH_MS == 1000);
    if (sp)
        menu_item_run(&sp->items[2]);
    sim_frames(2);
    T("Slow: marked, every 3 s", sp && !strcmp(sp->items[2].label, "* Slow") &&
                                     !strcmp(sp->items[1].label, "  Normal") &&
                                     REFRESH_MS == 3000);
    T("remembered", app_prefs_get_int("Monitor", "speed", -1) == 2);
    wm_close(w);
    sim_frames(3);
    sim_launch("MONITOR");
    sim_frames(3);
    sp = speed_menu(wm_focused_window());
    T("opened again: still Slow",
      REFRESH_MS == 3000 && sp && !strcmp(sp->items[2].label, "* Slow"));
    return fails;
}

int scen_calc(const char *name) {
    if (!strcmp(name, "monspeed"))
        return monspeed();
    if (!strcmp(name, "wallpaper"))
        return wallpaper();
    if (!strcmp(name, "calc"))
        return calc_scen();
    return -1;
}
