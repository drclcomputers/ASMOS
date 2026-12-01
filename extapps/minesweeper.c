// Copyright (c) 2026 @drclcomputers. All rights reserved.
//
// This work is licensed under the terms of the MIT license.
// For a copy, see <https://opensource.org/licenses/MIT>.

/*
 * Minesweeper, as Windows had it: Beginner (9x9, 10 mines), Intermediate
 * (16x16, 40), Expert (30x16, 99) or Custom; the first click is never a
 * mine (nor, when there is room, next to one); flags and question marks
 * (right button), opening the cells round a number whose flags are all
 * there (click the number); the mine counter, the timer, the face (click
 * it: a new game) and the best times, by name.
 *
 * The keyboard: the arrows move a cursor, Space or Enter opens (or, on a
 * number, opens round it), F flags, F2 starts again.
 */

#include "extapps/shim.h"

#define MAX_W 30
#define MAX_H 24
#define MAX_CELLS (MAX_W * MAX_H)

/* a cell: how many mines round it (0..8), and these */
#define C_COUNT 0x0F
#define C_MINE 0x10
#define C_OPEN 0x20
#define C_FLAG 0x40
#define C_MARK 0x80

enum { L_BEGINNER, L_INTERMEDIATE, L_EXPERT, L_CUSTOM, LEVELS };

static const struct {
    const char *name;
    int w, h, mines;
} LEVEL[3] = {
    {"Beginner", 9, 9, 10},
    {"Intermediate", 16, 16, 40},
    {"Expert", 30, 16, 99},
};

#define HEAD_H 24
#define MARGIN 6
#define FACE 18

typedef struct {
    window *win;
    control *view;
    int level, cols, rows, mines;
    int cs;
    int bx, by;
    uint8_t cell[MAX_CELLS];
    bool started, over, won;
    int opened, flags, exploded;

    uint32_t t0;
    int secs;

    int press;      /* the cell */
    bool chording;  /* on a number: its neighbours look pressed */
    bool holding;   /* the button is down on the board */
    bool face_down; /* on the face */
    int cur;        /* the keyboard's cell */
    bool marks;     /* question marks on */
    int best[3];
    char best_name[3][16];
    int new_best;

    int cw, ch, cm;
    char views[LEVELS + 1][20];
} ms_t;

app_descriptor minesweeper_app;

static ms_t *s_me;

// the board
static int at(const ms_t *s, int x, int y) { return y * s->cols + x; }

static int around(const ms_t *s, int i, int out[8]) {
    int x = i % s->cols, y = i / s->cols, n = 0;
    for (int dy = -1; dy <= 1; dy++)
        for (int dx = -1; dx <= 1; dx++) {
            int nx = x + dx, ny = y + dy;
            if ((dx || dy) && nx >= 0 && ny >= 0 && nx < s->cols &&
                ny < s->rows)
                out[n++] = at(s, nx, ny);
        }
    return n;
}

static void reset(ms_t *s) {
    memset(s->cell, 0, sizeof(s->cell));
    s->started = s->over = s->won = false;
    s->opened = s->flags = 0;
    s->exploded = -1;
    s->secs = 0;
    s->press = -1;
    s->holding = s->chording = s->face_down = false;
    if (s->cur >= s->cols * s->rows)
        s->cur = -1;
}

static void lay_mines(ms_t *s, int first) {
    int n = s->cols * s->rows;
    int near[8], nn = around(s, first, near);
    bool keep_near = s->mines <= n - 1 - nn;
    rand_seed(time_millis() ^ (uint32_t)(first * 2654435761u));
    for (int placed = 0; placed < s->mines;) {
        int i = rand_range(0, n - 1);
        if (i == first || (s->cell[i] & C_MINE))
            continue;
        bool is_near = false;
        for (int k = 0; k < nn; k++)
            is_near |= near[k] == i;
        if (is_near && keep_near)
            continue;
        s->cell[i] |= C_MINE;
        placed++;
    }
    for (int i = 0; i < n; i++) {
        int r[8], k = around(s, i, r), c = 0;
        for (int j = 0; j < k; j++)
            c += (s->cell[r[j]] & C_MINE) != 0;
        s->cell[i] = (uint8_t)((s->cell[i] & ~C_COUNT) | c);
    }
}

static void lose(ms_t *s, int i) {
    s->over = true;
    s->exploded = i;
    speaker_beep_async(110, 250);
}

static void save_best(void *user, const char *name) {
    ms_t *s = user;
    int l = s->new_best;
    s->new_best = -1;
    if (l < 0 || l > L_EXPERT)
        return;
    snprintf(s->best_name[l], sizeof(s->best_name[l]), "%s",
             name && name[0] ? name : "Anonymous");
    char key[8];
    snprintf(key, sizeof(key), "t%d", l);
    app_prefs_set_int("Minesweeper", key, s->best[l]);
    snprintf(key, sizeof(key), "n%d", l);
    app_prefs_set("Minesweeper", key, s->best_name[l]);
}

static void win(ms_t *s) {
    s->over = s->won = true;
    int n = s->cols * s->rows;
    for (int i = 0; i < n; i++)
        if ((s->cell[i] & C_MINE) && !(s->cell[i] & C_FLAG)) {
            s->cell[i] = (uint8_t)((s->cell[i] & ~C_MARK) | C_FLAG);
            s->flags++;
        }
    speaker_beep_async(880, 80);
    if (s->level <= L_EXPERT && s->secs < s->best[s->level]) {
        s->best[s->level] = s->secs;
        s->new_best = s->level;
        char msg[80];
        snprintf(msg, sizeof(msg),
                 "The fastest time for %s.\nPlease type your name:",
                 LEVEL[s->level].name);
        dlg_input(s->win, "Minesweeper", msg, s->best_name[s->level], 15, 0,
                  save_best, s);
    }
}

static void open_from(ms_t *s, int i) {
    static int stack[MAX_CELLS];
    int sp = 0;
    stack[sp++] = i;
    while (sp) {
        int c = stack[--sp];
        uint8_t v = s->cell[c];
        if (v & (C_OPEN | C_FLAG))
            continue;
        s->cell[c] = (uint8_t)((v & ~C_MARK) | C_OPEN);
        s->opened++;
        if (v & C_COUNT)
            continue;
        int r[8], k = around(s, c, r);
        for (int j = 0; j < k; j++)
            if (!(s->cell[r[j]] & (C_OPEN | C_FLAG | C_MINE)))
                stack[sp++] = r[j];
    }
}

static void check_win(ms_t *s) {
    if (!s->over && s->opened == s->cols * s->rows - s->mines)
        win(s);
}

static void reveal(ms_t *s, int i) {
    if (s->over || i < 0 || (s->cell[i] & (C_OPEN | C_FLAG)))
        return;
    if (!s->started) {
        lay_mines(s, i);
        s->started = true;
        s->t0 = time_millis();
        s->secs = 1;
    }
    if (s->cell[i] & C_MINE) {
        s->cell[i] |= C_OPEN;
        lose(s, i);
        return;
    }
    open_from(s, i);
    check_win(s);
}

static void chord(ms_t *s, int i) {
    if (s->over || !(s->cell[i] & C_OPEN) || !(s->cell[i] & C_COUNT))
        return;
    int r[8], k = around(s, i, r), f = 0;
    for (int j = 0; j < k; j++)
        f += (s->cell[r[j]] & C_FLAG) != 0;
    if (f != (s->cell[i] & C_COUNT))
        return;
    for (int j = 0; j < k && !s->over; j++)
        reveal(s, r[j]);
}

static void flag(ms_t *s, int i) {
    if (s->over || i < 0 || (s->cell[i] & C_OPEN))
        return;
    uint8_t v = s->cell[i];
    if (v & C_FLAG) {
        v = (uint8_t)(v & ~C_FLAG);
        s->flags--;
        if (s->marks)
            v |= C_MARK;
    } else if (v & C_MARK) {
        v = (uint8_t)(v & ~C_MARK);
    } else {
        v |= C_FLAG;
        s->flags++;
    }
    s->cell[i] = v;
}

// drawing
static const uint8_t NUM_COLOR[9] = {0,   LIGHT_BLUE, GREEN, LIGHT_RED, BLUE,
                                     RED, CYAN,       BLACK, DARK_GRAY};

static void raised(int x, int y, int w, int h) {
    fill_rect(x, y, w, h, LIGHT_GRAY);
    draw_line(x, y, x + w - 2, y, WHITE);
    draw_line(x, y, x, y + h - 2, WHITE);
    draw_line(x + w - 1, y, x + w - 1, y + h - 1, DARK_GRAY);
    draw_line(x, y + h - 1, x + w - 1, y + h - 1, DARK_GRAY);
}

static void sunken(int x, int y, int w, int h) {
    draw_line(x, y, x + w - 1, y, DARK_GRAY);
    draw_line(x, y, x, y + h - 1, DARK_GRAY);
    draw_line(x + w - 1, y, x + w - 1, y + h - 1, WHITE);
    draw_line(x, y + h - 1, x + w - 1, y + h - 1, WHITE);
}

static void disc(int cx, int cy, int r, uint8_t col) {
    for (int dy = -r; dy <= r; dy++) {
        int dx = 0;
        while ((dx + 1) * (dx + 1) + dy * dy <= r * r + r)
            dx++;
        draw_line(cx - dx, cy + dy, cx + dx, cy + dy, col);
    }
}

static void draw_mine(int x, int y, int cs) {
    int cx = x + cs / 2, cy = y + cs / 2, r = cs / 2 - 3;
    if (r < 1)
        r = 1;
    draw_line(cx - r - 1, cy, cx + r + 1, cy, BLACK);
    draw_line(cx, cy - r - 1, cx, cy + r + 1, BLACK);
    disc(cx, cy, r, BLACK);
    draw_dot(cx - r / 2, cy - r / 2, WHITE);
}

static void draw_flag(int x, int y, int cs) {
    int px = x + cs / 2, top = y + 2, bot = y + cs - 3;
    int fh = (bot - top) / 2 + 1;
    for (int k = 0; k < fh; k++) { /* the cloth: a triangle to the left */
        int wd = ((k < fh - 1 - k ? k : fh - 1 - k) + 1) * (cs >= 12 ? 2 : 1);
        draw_line(px - wd - 1, top + k, px, top + k, RED);
    }
    draw_line(px, top, px, bot, BLACK);
    draw_line(px - 2, bot, px + 2, bot, BLACK);
}

static void draw_cell(ms_t *s, int i, int x, int y) {
    int cs = s->cs;
    uint8_t v = s->cell[i];
    bool pressed = false;
    if (s->holding && !s->over && !(v & (C_OPEN | C_FLAG))) {
        if (i == s->press)
            pressed = true;
        else if (s->chording && s->press >= 0) {
            int r[8], k = around(s, s->press, r);
            for (int j = 0; j < k; j++)
                pressed |= r[j] == i;
        }
    }
    bool open = (v & C_OPEN) || pressed;

    bool show_mine = s->over && !s->won && (v & C_MINE) && !(v & C_FLAG);
    bool wrong = s->over && !s->won && (v & C_FLAG) && !(v & C_MINE);
    if (open || show_mine || wrong) {
        fill_rect(x, y, cs, cs, i == s->exploded ? RED : LIGHT_GRAY);
        draw_line(x, y, x + cs - 1, y, DARK_GRAY);
        draw_line(x, y, x, y + cs - 1, DARK_GRAY);
    } else {
        raised(x, y, cs, cs);
    }
    if ((v & C_OPEN) && !(v & C_MINE) && (v & C_COUNT)) {
        char t[2] = {(char)('0' + (v & C_COUNT)), 0};
        int f = cs >= 11 ? UI_FONT_BOLD : UI_FONT_SMALL;
        draw_string(x + (cs - text_width(t, f) + 1) / 2,
                    y + (cs - font_height(f) + 1) / 2, t,
                    NUM_COLOR[v & C_COUNT], f);
    } else if (show_mine || ((v & C_OPEN) && (v & C_MINE))) {
        draw_mine(x, y, cs);
    } else if (wrong) {
        draw_mine(x, y, cs);
        draw_line(x + 2, y + 2, x + cs - 3, y + cs - 3, RED);
        draw_line(x + cs - 3, y + 2, x + 2, y + cs - 3, RED);
    } else if (v & C_FLAG) {
        draw_flag(x, y, cs);
    } else if ((v & C_MARK) && !pressed) {
        int f = UI_FONT_SMALL;
        draw_string(x + (cs - text_width("?", f) + 1) / 2,
                    y + (cs - font_height(f) + 1) / 2, "?", BLACK, f);
    }
    if (i == s->cur && !s->over)
        draw_rect(x + 1, y + 1, cs - 2, cs - 2, BLACK);
}

static void counter(int x, int y, int v) {
    char t[8];
    if (v < -99)
        v = -99;
    if (v > 999)
        v = 999;
    if (v < 0)
        snprintf(t, sizeof(t), "-%02d", -v);
    else
        snprintf(t, sizeof(t), "%03d", v);
    int f = UI_FONT_BOLD, w = text_width("000", f) + 4;
    fill_rect(x, y, w, FACE, BLACK);
    sunken(x - 1, y - 1, w + 2, FACE + 2);
    draw_string(x + 2, y + (FACE - font_height(f)) / 2, t, LIGHT_RED, f);
}

static int counter_w(void) { return text_width("000", UI_FONT_BOLD) + 4; }

static void draw_face(ms_t *s, int x, int y) {
    if (s->face_down) {
        fill_rect(x, y, FACE, FACE, LIGHT_GRAY);
        draw_rect(x, y, FACE, FACE, DARK_GRAY);
    } else {
        raised(x, y, FACE, FACE);
    }
    int o = s->face_down ? 1 : 0;
    int cx = x + FACE / 2 + o, cy = y + FACE / 2 + o;
    disc(cx, cy, 6, YELLOW);
    if (s->won) { /* sunglasses */
        draw_line(cx - 5, cy - 2, cx + 5, cy - 2, BLACK);
        fill_rect(cx - 4, cy - 2, 3, 2, BLACK);
        fill_rect(cx + 2, cy - 2, 3, 2, BLACK);
    } else if (s->over) { /* X eyes */
        draw_line(cx - 4, cy - 3, cx - 2, cy - 1, BLACK);
        draw_line(cx - 2, cy - 3, cx - 4, cy - 1, BLACK);
        draw_line(cx + 2, cy - 3, cx + 4, cy - 1, BLACK);
        draw_line(cx + 4, cy - 3, cx + 2, cy - 1, BLACK);
    } else {
        draw_dot(cx - 2, cy - 2, BLACK);
        draw_dot(cx + 2, cy - 2, BLACK);
    }
    if (s->holding && !s->over) { /* "oh" */
        draw_rect(cx - 1, cy + 1, 3, 3, BLACK);
    } else if (s->over && !s->won) { /* a frown */
        draw_line(cx - 2, cy + 2, cx + 2, cy + 2, BLACK);
        draw_dot(cx - 3, cy + 3, BLACK);
        draw_dot(cx + 3, cy + 3, BLACK);
    } else { /* a smile */
        draw_line(cx - 2, cy + 3, cx + 2, cy + 3, BLACK);
        draw_dot(cx - 3, cy + 2, BLACK);
        draw_dot(cx + 3, cy + 2, BLACK);
    }
}

static void face_pos(const ms_t *s, int w, int *fx, int *fy) {
    (void)s;
    *fx = (w - FACE) / 2;
    *fy = MARGIN - 1;
}

static void paint(control *c, int x, int y, int w, int h) {
    ms_t *s = c->user;
    fill_rect(x, y, w, h, LIGHT_GRAY);

    sunken(x + MARGIN - 3, y + MARGIN - 3, w - 2 * MARGIN + 6, HEAD_H - 2);
    counter(x + MARGIN, y + MARGIN - 1, s->mines - s->flags);
    counter(x + w - MARGIN - counter_w(), y + MARGIN - 1, s->secs);
    int fx, fy;
    face_pos(s, w, &fx, &fy);
    draw_face(s, x + fx, y + fy);

    int bx = x + s->bx, by = y + s->by;
    sunken(bx - 3, by - 3, s->cols * s->cs + 6, s->rows * s->cs + 6);
    sunken(bx - 2, by - 2, s->cols * s->cs + 4, s->rows * s->cs + 4);
    for (int yy = 0; yy < s->rows; yy++)
        for (int xx = 0; xx < s->cols; xx++)
            draw_cell(s, at(s, xx, yy), bx + xx * s->cs, by + yy * s->cs);
}

// the mouse and the keyboard
static int cell_at(const ms_t *s, int mx, int my) {
    int x = mx - s->bx, y = my - s->by;
    if (x < 0 || y < 0)
        return -1;
    x /= s->cs, y /= s->cs;
    return x < s->cols && y < s->rows ? at(s, x, y) : -1;
}

static bool on_face(const ms_t *s, const control *c) {
    int fx, fy;
    face_pos(s, c->aw, &fx, &fy);
    return c->mx >= fx && c->mx < fx + FACE && c->my >= fy && c->my < fy + FACE;
}

static void new_game(ms_t *s) {
    reset(s);
    wm_invalidate(s->win);
}

static void on_view(control *c, int ev) {
    ms_t *s = c->user;
    switch (ev) {
    case EV_MOUSEDOWN:
    case EV_DBLCLICK:
        if (on_face(s, c)) {
            s->face_down = true;
            break;
        }
        s->holding = true;
        s->cur = -1;
        s->press = cell_at(s, c->mx, c->my);
        s->chording = s->press >= 0 && (s->cell[s->press] & C_OPEN);
        break;
    case EV_MOUSEMOVE:
        if (s->face_down)
            break;
        s->press = cell_at(s, c->mx, c->my);
        s->chording = s->press >= 0 && (s->cell[s->press] & C_OPEN);
        break;
    case EV_MOUSEUP:
        if (s->face_down) {
            s->face_down = false;
            if (on_face(s, c))
                new_game(s);
            break;
        }
        if (s->holding) {
            s->holding = false;
            int i = cell_at(s, c->mx, c->my);
            if (i >= 0 && !s->over) {
                if (s->cell[i] & C_OPEN)
                    chord(s, i);
                else
                    reveal(s, i);
            }
            s->press = -1;
            s->chording = false;
        }
        break;
    case EV_MENU: /* the right button: a flag (the Menu key: the cursor's) */
        if (mouse.right || mouse.right_clicked)
            flag(s, cell_at(s, c->mx, c->my));
        else
            flag(s, s->cur);
        break;
    case EV_KEY: {
        int x = s->cur >= 0 ? s->cur % s->cols : 0;
        int y = s->cur >= 0 ? s->cur / s->cols : 0;
        bool moved = true;
        switch (kb.last_scancode) {
        case LEFT_ARROW:
            x = x > 0 ? x - 1 : 0;
            break;
        case RIGHT_ARROW:
            x = x < s->cols - 1 ? x + 1 : x;
            break;
        case UP_ARROW:
            y = y > 0 ? y - 1 : 0;
            break;
        case DOWN_ARROW:
            y = y < s->rows - 1 ? y + 1 : y;
            break;
        default:
            moved = false;
        }
        if (moved) {
            s->cur = at(s, x, y);
            break;
        }
        if (kb.last_scancode == F2) {
            new_game(s);
        } else if (s->cur < 0) {
            s->cur = 0;
        } else if (kb.last_scancode == SPACE || kb.last_scancode == ENTER) {
            if (s->cell[s->cur] & C_OPEN)
                chord(s, s->cur);
            else
                reveal(s, s->cur);
        } else if (kb.last_char == 'f' || kb.last_char == 'F') {
            flag(s, s->cur);
        } else {
            return;
        }
        break;
    }
    default:
        return;
    }
    wm_invalidate(s->win);
}

// the window, for a board
static int cell_size(int cols, int rows) {
    int cs = 16;
    while (cs > 7 && (cols * cs + 2 * MARGIN + 3 > g_screen_width - 4 ||
                      rows * cs + HEAD_H + 2 * MARGIN + 20 + 12 >
                          g_screen_height - MENUBAR_H - TASKBAR_H))
        cs--;
    return cs;
}

static void set_labels(ms_t *s) {
    static const char *const N[LEVELS] = {"Beginner", "Intermediate", "Expert",
                                          "Custom..."};
    for (int l = 0; l < LEVELS; l++)
        snprintf(s->views[l], sizeof(s->views[l]), "%s %s",
                 l == s->level ? "*" : " ", N[l]);
    snprintf(s->views[LEVELS], sizeof(s->views[LEVELS]), "%s Marks (?)",
             s->marks ? "*" : " ");
}

static void build(ms_t *s) {
    if (s->view)
        ctl_destroy(s->view);
    s->cs = cell_size(s->cols, s->rows);
    int bw = s->cols * s->cs, bh = s->rows * s->cs;
    int w = bw + 2 * MARGIN, h = HEAD_H + bh + 2 * MARGIN;
    if (w < 3 * FACE + 2 * counter_w())
        w = 3 * FACE + 2 * counter_w();
    s->bx = (w - bw) / 2;
    s->by = HEAD_H + MARGIN;
    s->view = ctl_custom(s->win, 0, 0, w, h, paint, on_view, CS_FOCUSABLE);
    s->win->w = w + 3;
    s->win->h = h + 20;
    if (s->win->x + s->win->w > g_screen_width)
        s->win->x = g_screen_width > s->win->w ? g_screen_width - s->win->w : 0;
    if (s->win->y + s->win->h > g_screen_height - TASKBAR_H)
        s->win->y = g_screen_height - TASKBAR_H > s->win->h + MENUBAR_H
                        ? g_screen_height - TASKBAR_H - s->win->h
                        : MENUBAR_H;
    set_labels(s);
    reset(s);
    ctl_focus(s->view);
    wm_invalidate(s->win);
}

static void set_level(ms_t *s, int l, int w, int h, int m) {
    s->level = l;
    s->cols = w, s->rows = h, s->mines = m;
    app_prefs_set_int("Minesweeper", "level", l);
    if (l == L_CUSTOM) {
        app_prefs_set_int("Minesweeper", "w", w);
        app_prefs_set_int("Minesweeper", "h", h);
        app_prefs_set_int("Minesweeper", "m", m);
    }
    build(s);
}

static void m_new(void) { new_game(s_me); }
static void m_level(int l) {
    set_level(s_me, l, LEVEL[l].w, LEVEL[l].h, LEVEL[l].mines);
}
static void m_beginner(void) { m_level(L_BEGINNER); }
static void m_intermediate(void) { m_level(L_INTERMEDIATE); }
static void m_expert(void) { m_level(L_EXPERT); }

static void custom_typed(void *user, const char *t) {
    ms_t *s = user;
    if (!t)
        return;
    int v[3] = {0, 0, 0}, n = 0;
    for (const char *p = t; *p && n < 3;) {
        while (*p && (*p < '0' || *p > '9'))
            p++;
        if (!*p)
            break;
        while (*p >= '0' && *p <= '9')
            v[n] = v[n] * 10 + (*p++ - '0');
        n++;
    }
    if (n < 3) {
        dlg_message(s->win, "Custom Field",
                    "Type three numbers: the width, the height and the "
                    "mines, as 20 12 40.");
        return;
    }
    int w = v[0] < 9 ? 9 : v[0] > MAX_W ? MAX_W : v[0];
    int h = v[1] < 9 ? 9 : v[1] > MAX_H ? MAX_H : v[1];

    while (w > 9 && w * 7 + 2 * MARGIN + 3 > g_screen_width - 4)
        w--;
    while (h > 9 && h * 7 + HEAD_H + 2 * MARGIN + 32 >
                        g_screen_height - MENUBAR_H - TASKBAR_H)
        h--;
    int m = v[2] < 10 ? 10 : v[2];
    if (m > (w - 1) * (h - 1))
        m = (w - 1) * (h - 1);
    set_level(s, L_CUSTOM, w, h, m);
}

static void m_custom(void) {
    char t[24];
    snprintf(t, sizeof(t), "%d %d %d", s_me->cols, s_me->rows, s_me->mines);
    dlg_input(s_me->win, "Custom Field",
              "Width (9-30), height (9-24) and mines:", t, 20, 0, custom_typed,
              s_me);
}

static void m_marks(void) {
    s_me->marks = !s_me->marks;
    app_prefs_set_int("Minesweeper", "marks", s_me->marks);
    if (!s_me->marks)
        for (int i = 0; i < s_me->cols * s_me->rows; i++)
            s_me->cell[i] &= (uint8_t)~C_MARK;
    set_labels(s_me);
    wm_invalidate(s_me->win);
}

static void reset_scores(void *user, int choice) {
    ms_t *s = user;
    if (choice != 1)
        return;
    for (int l = 0; l < 3; l++) {
        s->best[l] = 999;
        snprintf(s->best_name[l], sizeof(s->best_name[l]), "Anonymous");
        char key[8];
        snprintf(key, sizeof(key), "t%d", l);
        app_prefs_set_int("Minesweeper", key, 999);
        snprintf(key, sizeof(key), "n%d", l);
        app_prefs_set("Minesweeper", key, "Anonymous");
    }
}

static void m_best(void) {
    ms_t *s = s_me;
    char msg[200];
    int k = 0;
    for (int l = 0; l < 3; l++)
        k += snprintf(msg + k, sizeof(msg) - k, "%s:  %d seconds  %s\n",
                      LEVEL[l].name, s->best[l], s->best_name[l]);
    static const char *const B[2] = {"OK", "Reset Scores"};
    dlg_ask(s->win, "Fastest Mine Sweepers", msg, B, 2, reset_scores, s);
}

static void m_close(void) { os_quit_app_by_desc(&minesweeper_app); }
static void m_about(void) {
    dlg_message(NULL, "About Minesweeper",
                "Minesweeper v1.0\nOpen every cell that has no mine.\n"
                "Left button: open. Right button: flag.\n"
                "Click a number with its flags all there:\n"
                "the cells round it open.");
}

static void ms_init(void *state) {
    ms_t *s = state;
    s_me = s;
    s->win = app_window(s, "Minesweeper", 40, 20, 120, 150, DARK_GRAY, 0);
    if (!s->win)
        return;
    s->win->lazy_custom = true;
    s->cur = -1;
    s->new_best = -1;
    s->marks = app_prefs_get_int("Minesweeper", "marks", 1) != 0;
    for (int l = 0; l < 3; l++) {
        char key[8];
        snprintf(key, sizeof(key), "t%d", l);
        s->best[l] = app_prefs_get_int("Minesweeper", key, 999);
        snprintf(key, sizeof(key), "n%d", l);
        if (!app_prefs_get("Minesweeper", key, s->best_name[l],
                           sizeof(s->best_name[l])))
            snprintf(s->best_name[l], sizeof(s->best_name[l]), "Anonymous");
    }
    int l = app_prefs_get_int("Minesweeper", "level", L_BEGINNER);
    if (l < 0 || l >= LEVELS)
        l = L_BEGINNER;
    s->level = l;
    if (l == L_CUSTOM) {
        s->cols = app_prefs_get_int("Minesweeper", "w", 9);
        s->rows = app_prefs_get_int("Minesweeper", "h", 9);
        s->mines = app_prefs_get_int("Minesweeper", "m", 10);
        if (s->cols < 9 || s->cols > MAX_W || s->rows < 9 || s->rows > MAX_H ||
            s->mines < 1 || s->mines > (s->cols - 1) * (s->rows - 1))
            s->level = L_BEGINNER;
    }
    if (s->level != L_CUSTOM) {
        s->cols = LEVEL[s->level].w;
        s->rows = LEVEL[s->level].h;
        s->mines = LEVEL[s->level].mines;
    }
    build(s);

    menu *g = window_add_menu(s->win, "Game");
    menu_add_item(g, "New    F2", m_new);
    menu_add_separator(g);
    menu_add_item(g, s->views[L_BEGINNER], m_beginner);
    menu_add_item(g, s->views[L_INTERMEDIATE], m_intermediate);
    menu_add_item(g, s->views[L_EXPERT], m_expert);
    menu_add_item(g, s->views[L_CUSTOM], m_custom);
    menu_add_separator(g);
    menu_add_item(g, s->views[LEVELS], m_marks);
    menu_add_separator(g);
    menu_add_item(g, "Best Times...", m_best);
    menu_add_separator(g);
    menu_add_item(g, "Close", m_close);
    menu_add_item(g, "About Minesweeper", m_about);
}

static void ms_frame(void *state) {
    ms_t *s = state;
    if (!s->win || !s->started || s->over)
        return;
    int t = 1 + (int)((time_millis() - s->t0) / 1000);
    if (t > 999)
        t = 999;
    if (t != s->secs) {
        s->secs = t;
        wm_invalidate(s->win);
    }
}

APP_META("Minesweeper", ms_t, true, 0, ms_init, ms_frame, NULL);
