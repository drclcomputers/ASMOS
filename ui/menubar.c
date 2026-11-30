// Copyright (c) 2026 @drclcomputers. All rights reserved.
//
// This work is licensed under the terms of the MIT license.
// For a copy, see <https://opensource.org/licenses/MIT>.

#include "ui/menubar.h"
#include "config/runtime_config.h"
#include "os/appload.h"
#include "ui/uifont.h"

#include "lib/alloc.h"
#include "lib/graphics.h"
#include "lib/memory.h"
#include "lib/string.h"
#include "lib/time.h"
#include "os/os.h"
#include "ui/window.h"

#include "config/config.h"
#include "drivers/keyboard.h"
#include "drivers/mouse.h"
#include "os/os.h"

#define BAR_BG LIGHT_GRAY
#define BAR_FG WHITE
#define DROP_BG CYAN
#define DROP_FG WHITE
#define DROP_SEL RED
#define DROP_SEP WHITE
#define DROP_DIS WHITE
#define PADDING 4
#define CLOCK_CHARS (g_cfg.clock_12h ? 11 : 8)
#define CLOCK_W (CLOCK_CHARS * 5 + PADDING * 2)

void menubar_init(void) {
    memset(&g_menubar, 0, sizeof(menubar));
    g_menubar.open_index = -1;
    g_menubar.sub_item = -1;
    g_menubar.prev_x = g_menubar.next_x = -1;
}

menu *menubar_add_menu(menubar *mb, char *title) {
    if (mb->menu_count >= MAX_MENUS)
        return 0;
    menu *m = &mb->menus[mb->menu_count++];
    memset(m, 0, sizeof(menu));
    m->title = title;
    m->open = false;
    return m;
}

void (*g_menu_call_hook)(void *state, MenuActionUD fn, void *user);

static menu_item *new_item(menu *m) {
    if (!m)
        return NULL;
    if (!m->items) {
        if (m->cap <= 0)
            m->cap = MAX_MENU_ITEMS;
        m->items = kzalloc((uint32_t)m->cap * sizeof(menu_item));
        if (!m->items)
            return NULL;
    }
    if (m->item_count >= m->cap)
        return NULL;
    menu_item *it = &m->items[m->item_count++];
    memset(it, 0, sizeof(*it));
    return it;
}

void menu_reserve(menu *m, int n) {
    if (!m || m->items)
        return;
    m->cap = n < 1 ? 1 : n > MENU_ITEMS_MAX ? MENU_ITEMS_MAX : n;
}

void menu_add_item(menu *m, char *label, MenuAction action) {
    menu_item *it = new_item(m);
    if (!it)
        return;
    it->label = label;
    it->action = action;
}

void menu_add_item_ud(menu *m, char *label, MenuActionUD action,
                      void *userdata) {
    menu_item *it = new_item(m);
    if (!it)
        return;
    it->label = label;
    it->action_ud = action;
    it->userdata = userdata;
}

menu *menu_add_submenu(menu *m, char *label) {
    if (!m || m->is_sub || (m->items && m->item_count >= m->cap) ||
        (!m->items && m->item_count >= (m->cap ? m->cap : MAX_MENU_ITEMS)))
        return NULL;
    menu *sub = kzalloc(sizeof(menu));
    if (!sub)
        return NULL;
    menu_item *it = new_item(m);
    if (!it) {
        kfree(sub);
        return NULL;
    }
    sub->title = label;
    sub->is_sub = true;
    it->label = label;
    it->sub = sub;
    return sub;
}

void menu_free_subs(menu *m) {
    for (int i = 0; m->items && i < m->item_count; i++)
        if (m->items[i].sub) {
            kfree(m->items[i].sub->items);
            kfree(m->items[i].sub);
            m->items[i].sub = NULL;
        }
}

void menu_free(menu *m) {
    menu_free_subs(m);
    kfree(m->items);
    m->items = NULL;
    m->item_count = 0;
}

void menu_clear(menu *m) {
    menu_free_subs(m);
    m->item_count = 0;
}

void menu_add_separator(menu *m) {
    menu_item *it = new_item(m);
    if (it)
        it->disabled = true;
}

static void call_item(void *item, void *unused) {
    const menu_item *it = (const menu_item *)item;
    (void)unused;
    if (it->action_ud)
        it->action_ud(it->userdata);
    else if (it->action)
        it->action();
}

/* .APP items through their hook */
void menu_item_run(const menu_item *item) {
    wm_invalidate_all();
    menu_item it = *item;
    if (it.dyn_state && g_menu_call_hook)
        g_menu_call_hook(it.dyn_state, it.action_ud, it.userdata);
    else if (it.action_ud || it.action)
        os_guard_call(os_instance_of_window(wm_focused_window()), call_item,
                      &it, NULL, "a menu command");
}

void menu_enable_last(menu *m, bool on) {
    if (m->item_count > 0 && m->items[m->item_count - 1].label)
        m->items[m->item_count - 1].disabled = !on;
}

void menubar_close_all(menubar *mb) {
    for (int i = 0; i < mb->menu_count; i++)
        mb->menus[i].open = false;
    mb->open_index = -1;
    mb->sub_item = -1;
    mb->scroll_of = mb->sub_scroll_of = -1;
}

#define PAGE_BTN_W 14

void menubar_layout(menubar *mb) {
    if (mb->first >= mb->menu_count)
        mb->first = 0, mb->npages = 0;
    int x = 2 + CLOCK_W, right = SCREEN_WIDTH - 2;
    mb->prev_x = mb->next_x = -1;
    if (mb->first > 0) {
        mb->prev_x = x;
        x += PAGE_BTN_W + 2;
    }
    int i;
    for (i = 0; i < mb->first; i++)
        mb->menus[i].bar_x = mb->menus[i].bar_w = 0;
    bool full = false;
    for (; i < mb->menu_count; i++) {
        menu *m = &mb->menus[i];
        int tw = text_width(m->title, UI_FONT_SMALL) + PADDING * 2;
        int need = tw + (i < mb->menu_count - 1 ? PAGE_BTN_W + 4 : 0);
        if (full || (i > mb->first && x + need > right)) {
            full = true;
            m->bar_x = m->bar_w = 0;
            if (mb->next_x < 0)
                mb->next_x = right - PAGE_BTN_W;
            continue;
        }
        m->bar_x = x;
        m->bar_w = tw;
        x += tw + 2;
    }
}

/* the first menu of the next page */
static int next_page_start(const menubar *mb) {
    for (int i = mb->menu_count - 1; i >= mb->first; i--)
        if (mb->menus[i].bar_w)
            return i + 1;
    return mb->first + 1;
}

static void draw_page_btn(int x, bool next) {
    fill_rect(x, 1, PAGE_BTN_W, MENUBAR_H - 2, DARK_GRAY);
    /* two small triangles: << or >> */
    for (int t = 0; t < 2; t++) {
        int ax = x + 3 + t * 5, ay = MENUBAR_H / 2;
        for (int k = 0; k < 4; k++) {
            int col = next ? ax + k : ax + 3 - k;
            fill_rect(col, ay - 3 + k, 1, 7 - 2 * k, BAR_FG);
        }
    }
}

void menubar_clock_text(char *out) {
    time_full_t t = time_rtc_local();
    cfg_time_text(&t, !g_cfg.clock_no_secs, out, MENUBAR_CLOCK_SZ);
}

// dropdowns
#define ARROW_W 8

static int drop_width(const menu *m) {
    int dw = MENU_ITEM_MIN_W;
    bool subs = false;
    for (int j = 0; j < m->item_count; j++) {
        if (!m->items[j].label)
            continue;
        subs |= m->items[j].sub != NULL;
        int iw = text_width(m->items[j].label, UI_FONT_SMALL) + PADDING * 2 + 4;
        if (iw > dw)
            dw = iw;
    }
    return dw + (subs ? ARROW_W : 0);
}

/* A long menu */
static int max_rows(int y) {
    int r = (SCREEN_HEIGHT - 2 - y) / MENU_ITEM_H;
    return r < 3 ? 3 : r;
}
static bool scrolls(const menu *m, int y) {
    return m->item_count > max_rows(y);
}

static int rows_of(const menu *m, int y) {
    if (!m->item_count)
        return 1;
    return scrolls(m, y) ? max_rows(y) : m->item_count;
}

static int clamp_scroll(const menu *m, int y, int sc) {
    if (!scrolls(m, y))
        return 0;
    int most = m->item_count - (max_rows(y) - 2);
    return sc < 0 ? 0 : sc > most ? most : sc;
}

#define ROW_UP -2
#define ROW_DOWN -3

static int item_at(const menu *m, int y, int sc, int r) {
    int rows = rows_of(m, y);
    if (r < 0 || r >= rows || !m->item_count)
        return -1;
    if (!scrolls(m, y))
        return r;
    if (r == 0)
        return ROW_UP;
    if (r == rows - 1)
        return ROW_DOWN;
    return sc + r - 1;
}

static int row_of(const menu *m, int y, int sc, int i) {
    if (!scrolls(m, y))
        return i;
    int r = i - sc + 1;
    return r >= 1 && r < max_rows(y) - 1 ? r : -1;
}

static int drop_scroll(menubar *mb) {
    if (mb->scroll_of != mb->open_index) {
        mb->scroll_of = mb->open_index;
        mb->scroll = 0;
    }
    return mb->scroll;
}
static int sub_scroll(menubar *mb) {
    if (mb->sub_scroll_of != mb->sub_item) {
        mb->sub_scroll_of = mb->sub_item;
        mb->sub_scroll = 0;
    }
    return mb->sub_scroll;
}

/* where the open menu's submenu goes: right of the item, or left of the
 * dropdown if that runs off the screen */
static bool sub_rect(menubar *mb, int *x, int *y, int *w, int *h) {
    if (mb->open_index < 0 || mb->sub_item < 0)
        return false;
    const menu *m = &mb->menus[mb->open_index];
    if (mb->sub_item >= m->item_count || !m->items[mb->sub_item].sub)
        return false;
    int row = row_of(m, MENUBAR_H, drop_scroll(mb), mb->sub_item);
    if (row < 0)
        return false;
    const menu *sm = m->items[mb->sub_item].sub;
    int dw = drop_width(m);
    *w = drop_width(sm);
    *x = m->bar_x + dw - 2;
    if (*x + *w > SCREEN_WIDTH - 2)
        *x = m->bar_x - *w + 2;
    if (*x < 0)
        *x = 0;
    *y = MENUBAR_H + row * MENU_ITEM_H;
    int full = (sm->item_count ? sm->item_count : 1) * MENU_ITEM_H;
    if (*y + full > SCREEN_HEIGHT - 2)
        *y = SCREEN_HEIGHT - 2 - full;
    if (*y < MENUBAR_H)
        *y = MENUBAR_H;
    *h = rows_of(sm, *y) * MENU_ITEM_H;
    return true;
}

static void arrow_row(int x, int iy, int dw, bool up, bool live) {
    unsigned char fg = live ? DROP_FG : DROP_DIS;
    int ax = x + dw / 2, ay = iy + MENU_ITEM_H / 2;
    for (int k = 0; k < 4; k++)
        fill_rect(ax - k, up ? ay - 2 + k : ay + 1 - k, 2 * k + 1, 1, fg);
}

static void draw_drop(const menu *m, int x, int y, int sel_item, int sc) {
    int dw = drop_width(m);
    if (!m->item_count) { /* an empty group */
        fill_rect(x + 2, y + 2, dw, MENU_ITEM_H, BLACK);
        fill_rect(x, y, dw, MENU_ITEM_H, DROP_BG);
        draw_rect(x, y, dw, MENU_ITEM_H, BLACK);
        draw_string(x + PADDING, y + 2, "(empty)", DROP_DIS, UI_FONT_SMALL);
        return;
    }
    int rows = rows_of(m, y);
    int dh = rows * MENU_ITEM_H;
    fill_rect(x + 2, y + 2, dw, dh, BLACK);
    fill_rect(x, y, dw, dh, DROP_BG);
    draw_rect(x, y, dw, dh, BLACK);

    for (int r = 0; r < rows; r++) {
        int iy = y + r * MENU_ITEM_H, j = item_at(m, y, sc, r);
        if (j == ROW_UP || j == ROW_DOWN) {
            arrow_row(x, iy, dw, j == ROW_UP,
                      j == ROW_UP ? sc > 0 : sc < clamp_scroll(m, y, 1 << 20));
            continue;
        }
        if (j < 0 || j >= m->item_count)
            continue;
        const menu_item *it = &m->items[j];

        if (!it->label) {
            int sy = iy + MENU_ITEM_H / 2;
            draw_string(x + 2, sy, "---", DROP_SEP, 2);
            continue;
        }

        bool hovered = mouse.x >= x && mouse.x < x + dw && mouse.y >= iy &&
                       mouse.y < iy + MENU_ITEM_H;
        if ((hovered || j == sel_item) && !it->disabled)
            fill_rect(x + 1, iy, dw - 2, MENU_ITEM_H, DROP_SEL);

        unsigned char fg = it->disabled ? DROP_DIS : DROP_FG;
        draw_string(x + PADDING, iy + 2, it->label, fg, UI_FONT_SMALL);
        if (it->sub) {
            int ax = x + dw - ARROW_W, ay = iy + MENU_ITEM_H / 2;
            for (int k = 0; k < 4; k++)
                fill_rect(ax + k, ay - 3 + k, 1, 7 - 2 * k, fg);
        }
    }
}

static bool scroll_rows(const menu *m, int y, int *sc, int j, bool click) {
    static uint32_t s_last;
    if (j != ROW_UP && j != ROW_DOWN)
        return false;
    if (click || pit_ticks - s_last >= 100) {
        s_last = pit_ticks;
        *sc = clamp_scroll(m, y, *sc + (j == ROW_UP ? -1 : 1));
        wm_invalidate_all();
    }
    return true;
}

void menubar_draw(menubar *mb) {
    fill_rect(0, 0, SCREEN_WIDTH, MENUBAR_H, BAR_BG);

    int cursor_x = 2;

    char clock_str[MENUBAR_CLOCK_SZ];
    menubar_clock_text(clock_str);
    draw_string(cursor_x, 2, clock_str, BAR_FG, 2);
    cursor_x += CLOCK_W;

    (void)cursor_x;
    menubar_layout(mb);
    if (mb->prev_x >= 0)
        draw_page_btn(mb->prev_x, false);
    if (mb->next_x >= 0)
        draw_page_btn(mb->next_x, true);
    for (int i = 0; i < mb->menu_count; i++) {
        menu *m = &mb->menus[i];
        if (!m->bar_w)
            continue;
        if (m->open)
            fill_rect(m->bar_x, 0, m->bar_w, MENUBAR_H, DROP_SEL);
        draw_string(m->bar_x + PADDING, 2, m->title, BAR_FG, UI_FONT_SMALL);
    }

    /* the open dropdown and its submenu, over everything */
    if (mb->open_index >= 0) {
        menu *m = &mb->menus[mb->open_index];
        draw_drop(m, m->bar_x, MENUBAR_H, mb->sub_item, drop_scroll(mb));
        int sx, sy, sw, sh;
        if (sub_rect(mb, &sx, &sy, &sw, &sh))
            draw_drop(m->items[mb->sub_item].sub, sx, sy, -1, sub_scroll(mb));
    }
}

void menubar_update(menubar *mb) {
    menubar_layout(mb);
    if (mb->open_index >= 0 && kb.key_pressed) {
        if (kb.last_scancode == ESC)
            menubar_close_all(mb);
        kb.key_pressed = false;
        kb.last_char = 0;
    }
    if (mouse.left_clicked && mouse.y < MENUBAR_H) {
        g_menubar_click_consumed = true;
        mouse.left_clicked = false;

        if (mouse.x < 2 + CLOCK_W) {
            appload_run_named("Clock", NULL);
            return;
        }
        if (mb->next_x >= 0 && mouse.x >= mb->next_x &&
            mouse.x < mb->next_x + PAGE_BTN_W) { /* >> */
            menubar_close_all(mb);
            if (mb->npages < MAX_MENUS)
                mb->pages[mb->npages++] = mb->first;
            mb->first = next_page_start(mb);
            menubar_layout(mb);
            return;
        }
        if (mb->prev_x >= 0 && mouse.x >= mb->prev_x &&
            mouse.x < mb->prev_x + PAGE_BTN_W) { /* << */
            menubar_close_all(mb);
            mb->first = mb->npages ? mb->pages[--mb->npages] : 0;
            menubar_layout(mb);
            return;
        }

        for (int i = 0; i < mb->menu_count; i++) {
            menu *m = &mb->menus[i];
            if (mouse.x >= m->bar_x && mouse.x < m->bar_x + m->bar_w) {
                if (m->open) {
                    menubar_close_all(mb);
                } else {
                    menubar_close_all(mb);
                    m->open = true;
                    mb->open_index = i;
                }
                return;
            }
        }
        menubar_close_all(mb);
        return;
    }

    /* the submenu */
    if (mb->open_index >= 0) {
        menu *m = &mb->menus[mb->open_index];
        int dw = drop_width(m), dy = MENUBAR_H;
        int sx, sy, sw, sh;
        bool in_sub = sub_rect(mb, &sx, &sy, &sw, &sh) && mouse.x >= sx &&
                      mouse.x < sx + sw && mouse.y >= sy && mouse.y < sy + sh;
        int dsc = drop_scroll(mb);
        if (in_sub) {
            const menu *sm = m->items[mb->sub_item].sub;
            int ssc = sub_scroll(mb);
            int j = item_at(sm, sy, ssc, (mouse.y - sy) / MENU_ITEM_H);
            if (scroll_rows(sm, sy, &ssc, j, mouse.left_clicked)) {
                mb->sub_scroll = ssc;
                if (mouse.left_clicked) {
                    g_menubar_click_consumed = true;
                    mouse.left_clicked = false;
                }
                return;
            }
        }
        int over = -1;
        if (!in_sub && mouse.x >= m->bar_x && mouse.x < m->bar_x + dw &&
            mouse.y >= dy && mouse.y < dy + rows_of(m, dy) * MENU_ITEM_H)
            over = item_at(m, dy, dsc, (mouse.y - dy) / MENU_ITEM_H);
        if (over == ROW_UP || over == ROW_DOWN) {
            scroll_rows(m, dy, &dsc, over, mouse.left_clicked);
            mb->scroll = dsc;
            if (mouse.left_clicked) {
                g_menubar_click_consumed = true;
                mouse.left_clicked = false;
            }
            return;
        }
        if (over >= 0 && over < m->item_count) {
            int idx = over;
            const menu_item *it = &m->items[idx];
            int want = it->sub && !it->disabled ? idx : -1;

            static int s_pending = -2;
            static uint32_t s_since;
            if (want == mb->sub_item) {
                s_pending = -2;
            } else if (mb->sub_item < 0) {
                mb->sub_item = want;
            } else if (want != s_pending) {
                s_pending = want;
                s_since = pit_ticks;
            } else if (pit_ticks - s_since >= 250) {
                mb->sub_item = want;
                s_pending = -2;
            }
        }
        if (in_sub && mouse.left_clicked) {
            g_menubar_click_consumed = true;
            mouse.left_clicked = false;
            const menu *sm = m->items[mb->sub_item].sub;
            int idx =
                item_at(sm, sy, sub_scroll(mb), (mouse.y - sy) / MENU_ITEM_H);
            if (idx >= 0 && idx < sm->item_count) {
                const menu_item *it = &sm->items[idx];
                if (it->label && !it->disabled && !it->sub)
                    menu_item_run(it);
            }
            menubar_close_all(mb);
            return;
        }
    }

    if (mb->open_index >= 0 && mouse.left_clicked) {
        menu *m = &mb->menus[mb->open_index];
        int dy = MENUBAR_H;
        int dw = drop_width(m);

        if (mouse.x >= m->bar_x && mouse.x < m->bar_x + dw && mouse.y >= dy &&
            mouse.y < dy + rows_of(m, dy) * MENU_ITEM_H) {
            g_menubar_click_consumed = true;
            mouse.left_clicked = false;

            int idx =
                item_at(m, dy, drop_scroll(mb), (mouse.y - dy) / MENU_ITEM_H);
            if (idx >= 0 && idx < m->item_count) {
                menu_item *it = &m->items[idx];
                if (it->sub) {
                    mb->sub_item = it->disabled ? -1 : idx;
                    return;
                }
                if (it->label && !it->disabled)
                    menu_item_run(it);
            }
            menubar_close_all(mb);
        } else {
            g_menubar_click_consumed = true;
            mouse.left_clicked = false;
            menubar_close_all(mb);
        }
        return;
    }

    if (mb->open_index >= 0 && mouse.y < MENUBAR_H) {
        for (int i = 0; i < mb->menu_count; i++) {
            menu *m = &mb->menus[i];
            if (i == mb->open_index)
                continue;
            if (mouse.x >= m->bar_x && mouse.x < m->bar_x + m->bar_w) {
                menubar_close_all(mb);
                m->open = true;
                mb->open_index = i;
                return;
            }
        }
    }
}
