// Copyright (c) 2026 @drclcomputers. All rights reserved.
//
// This work is licensed under the terms of the MIT license.
// For a copy, see <https://opensource.org/licenses/MIT>.

#ifndef MENUBAR_H_
#define MENUBAR_H_

#include "lib/core.h"
#include "lib/string.h"

#define MAX_MENUS 17

#define MAX_MENU_ITEMS 16
#define MENU_ITEMS_MAX 128
#define MENU_ITEM_H 10
#define MENU_ITEM_MIN_W 60

typedef void (*MenuAction)(void);
typedef void (*MenuActionUD)(void *userdata);

struct menu;

typedef struct {
    char *label;
    struct menu *sub; /* a submenu or NULL */
    MenuAction action;
    MenuActionUD action_ud;
    void *userdata;
    void *dyn_state; /* set for .APP items: called through the app guard */
    bool disabled;
} menu_item;

typedef struct menu {
    char *title;
    menu_item *items; /* allocated at the first item  */
    int item_count;
    int cap;
    bool open;
    bool is_sub; /* a submenu: no submenus inside it */
    int bar_x;
    int bar_w;
} menu;

typedef struct {
    menu menus[MAX_MENUS];
    int menu_count;
    int open_index;
    int sub_item; /* item of the open menu whose submenu shows, or -1 */

    int first;                    /* first menu shown */
    int pages[MAX_MENUS], npages; /* where the earlier pages start (<<) */
    int prev_x, next_x;           /* the << and >> buttons, -1 = not shown */
    const void *owner;
    int scroll, sub_scroll;       /* a long dropdown's (submenu's) first item */
    int scroll_of, sub_scroll_of; /* the menu / submenu item they are of */
} menubar;

extern menubar g_menubar;

void menubar_init(void);
menu *menubar_add_menu(menubar *mb, char *title);
void menu_add_item(menu *m, char *label, MenuAction action);
void menu_add_item_ud(menu *m, char *label, MenuActionUD action,
                      void *userdata);
void menu_add_separator(menu *m);

menu *menu_add_submenu(menu *m, char *label);
void menu_free_subs(menu *m);

void menu_reserve(menu *m, int n);

void menu_free(menu *m);
void menu_clear(menu *m);                /* no items -> frees the submenus */
void menu_enable_last(menu *m, bool on); /* grey out the last item */
void menu_item_run(const menu_item *it); /* run its command */

extern void (*g_menu_call_hook)(void *state, MenuActionUD fn, void *user);
void menubar_layout(menubar *mb);
void menubar_draw(menubar *mb);
void menubar_update(menubar *mb);
void menubar_close_all(menubar *mb);

#define MENUBAR_CLOCK_SZ 12
void menubar_clock_text(char *out);

#endif
