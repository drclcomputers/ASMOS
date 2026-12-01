// Copyright (c) 2026 @drclcomputers. All rights reserved.
//
// This work is licensed under the terms of the MIT license.
// For a copy, see <https://opensource.org/licenses/MIT>.

#ifndef OS_APPAPI_H
#define OS_APPAPI_H

/* Stable API table passed to v2 .APP callbacks; built-ins use os/api.h.
 * Packages must call through this table, not kernel symbols. Append members
 * only and update size rather than version. */

#include "config/runtime_config.h"
#include "drivers/ata.h"
#include "drivers/fdd.h"
#include "drivers/joystick.h"
#include "drivers/keyboard.h"
#include "drivers/mouse.h"
#include "fs/fdformat.h"
#include "fs/install.h"
#include "lib/bmp.h"
#include "lib/core.h"
#include "lib/image.h"
#include "lib/time.h"
#include "network/net.h"
#include "os/clipboard.h"
#include "ui/controls.h"
#include "ui/dialogs.h"
#include "ui/window.h"

typedef struct ui_api {
    uint32_t size;

    window *(*app_window)(void *state, const char *title, int x, int y, int w,
                          int h, uint8_t bar_color, uint32_t flags);
    void (*client_rect)(const window *w, int *x, int *y, int *cw, int *ch);

    control *(*label)(window *, int, int, int, int, const char *, uint32_t);
    control *(*button)(window *, int, int, int, int, const char *, int,
                       ctl_handler);
    control *(*check)(window *, int, int, int, const char *, bool, ctl_handler);
    control *(*radio)(window *, int, int, int, const char *, int, bool,
                      ctl_handler);
    control *(*edit)(window *, int, int, int, int, const char *, int, uint32_t,
                     ctl_handler);
    control *(*list)(window *, int, int, int, int, uint32_t, ctl_handler);
    control *(*combo)(window *, int, int, int, ctl_handler);
    control *(*vscroll)(window *, int, int, int, ctl_handler);
    control *(*hscroll)(window *, int, int, int, ctl_handler);
    control *(*slider)(window *, int, int, int, int, int, int, ctl_handler);
    control *(*progress)(window *, int, int, int, int, int);
    control *(*group)(window *, int, int, int, int, const char *);
    control *(*tabs)(window *, int, int, int, const char *, ctl_handler);
    control *(*custom)(window *, int, int, int, int, ctl_painter, ctl_handler,
                       uint32_t);

    void (*destroy)(control *);
    void (*set_text)(control *, const char *);
    const char *(*text)(const control *);
    void (*set_value)(control *, int);
    int (*value)(const control *);
    void (*set_range)(control *, int, int, int);
    void (*show)(control *, bool);
    void (*enable)(control *, bool);
    void (*focus)(control *);
    void (*set_handler)(control *, ctl_handler, void *);
    void (*set_colors)(control *, uint8_t, uint8_t);
    void (*style_add)(control *, uint32_t);
    void (*move)(control *, int, int, int, int);
    void (*on_page)(control *, control *, int);
    control *(*by_id)(window *, int);

    int (*list_add)(control *, const char *);
    int (*list_add_data)(control *, const char *, uint32_t);
    void (*list_set)(control *, int, const char *);
    void (*list_remove)(control *, int);
    void (*list_clear)(control *);
    int (*list_count)(const control *);
    const char *(*list_get)(const control *, int);
    uint32_t (*list_data)(const control *, int);
    int (*list_sel)(const control *);
    void (*list_set_sel)(control *, int);
    void (*list_set_columns)(control *, const int *, int);

    void (*edit_select)(control *, int, int);
    void (*edit_insert)(control *, const char *);
    int (*edit_line_of)(const control *, int);
    int (*edit_col_of)(const control *, int);
    void (*edit_goto)(control *, int, int);
    bool (*edit_find)(control *, const char *, bool);

    void (*message)(window *, const char *, const char *);
    void (*confirm)(window *, const char *, const char *, dlg_bool_cb, void *);
    void (*input)(window *, const char *, const char *, const char *, int,
                  uint32_t, dlg_text_cb, void *);
    void (*open_file)(window *, const char *, const char *, const char *,
                      dlg_text_cb, void *);
    void (*save_file)(window *, const char *, const char *, const char *,
                      const char *, dlg_text_cb, void *);

    void (*edit_copy)(control *);
    void (*edit_cut)(control *);
    void (*edit_paste)(control *);

    menu *(*add_menu)(window *w, const char *title);
    void (*menu_item)(menu *m, const char *label, void (*fn)(void *state));
    void (*menu_separator)(menu *m);

    void (*input_check)(window *, const char *, const char *, const char *, int,
                        uint32_t, const char *, bool *, dlg_text_cb, void *);

    menu *(*popup_menu)(void);
    void (*popup_show)(int x, int y);         /* screen coordinates */
    void (*popup_show_for)(const control *c); /* at c->mx/my */
    void (*menu_enable)(menu *m, bool on);    /* greys out the last item */
    bool (*menu_from_key)(void);

    void (*set_tooltip)(control *c, const char *text); /* copied */

    control *(*tree)(window *, int, int, int, int, uint32_t, ctl_handler);
    int (*tree_add)(control *, int parent, const char *, uint32_t, bool);
    void (*tree_clear)(control *);
    void (*tree_clear_children)(control *, int);
    int (*tree_parent)(const control *, int);
    int (*tree_first_child)(const control *, int);
    int (*tree_next_sibling)(const control *, int);
    const char *(*tree_text)(const control *, int);
    void (*tree_set_text)(control *, int, const char *);
    uint32_t (*tree_data)(const control *, int);
    int (*tree_sel)(const control *);
    void (*tree_set_sel)(control *, int);
    void (*tree_expand)(control *, int, bool);
    bool (*tree_is_expanded)(const control *, int);
    int (*tree_event_node)(const control *);
    void (*tree_path)(const control *, int, char *, int);
    int (*tree_find_path)(control *, const char *);

    void (*edit_select_all)(control *);

    control *(*status)(window *, const char *); /* status bar */

    void (*color)(window *owner, const char *title, const uint8_t rgb[3],
                  int preview, dlg_color_cb cb, void *user);

    void (*ask_save)(window *win, bool (*save)(window *win));
    void (*set_unsaved)(window *win, bool unsaved);
    void (*close)(window *win);
    void (*ask)(window *owner, const char *title, const char *msg,
                const char *const *buttons, int n, dlg_int_cb cb, void *user);
} ui_api_t;

#define OS_API_VERSION 1

typedef struct {
    char name[64];     /* its long name, if it has one: "My Game.sav" */
    char dos_name[13]; /* the 8.3 name DOS sees: "MYGAME~1.SAV" */
    uint8_t attr;      /* APP_ATTR_* */
    uint32_t size;     /* bytes (0 for a folder) */
    uint16_t date;     /* FAT: (year-1980)<<9 | month<<5 | day */
    uint16_t time;     /* FAT: hour<<11 | min<<5 | sec/2 */
} app_dirent_t;

typedef struct {
    uint32_t size;
    time_full_t (*now)(void);
    int (*days_in_month)(int m, int y);
    bool (*date_valid)(int y, int m, int d);
    int32_t (*days_from_civil)(int y, int m, int d);
    void (*civil_from_days)(int32_t z, int *y, int *m, int *d);
    int (*weekday)(int y, int m, int d);
    int (*iso_week)(int y, int m, int d);
    const char *(*month_name)(int m);
    const char *(*weekday_name)(int wd);
    void (*alarm_get)(bool *set, int *hour, int *minute);
    void (*alarm_set)(bool set, int hour, int minute);
    void (*format_time)(const time_full_t *t, bool secs, char *out, int sz);
    void (*format_date)(const time_full_t *t, char *out, int sz);
} app_time_api_t;

/* sound: the PC speaker, and one sound file at a time */
typedef struct {
    uint32_t size;
    void (*beep)(uint32_t hz, uint32_t ms); /* returns at once */
    bool (*has_sb)(void);                   /* Sound Blaster found */
    bool (*has_fm)(void);                   /* OPL2 / AdLib found */
    void (*set_volume)(int v);              /* 0..255, all outputs */
    const char *(*open)(const char *path);
    void (*close)(void);
    void (*play)(void);
    void (*pause)(void); /* toggles */
    void (*stop)(void);
    void (*set_loop)(bool loop);
    bool (*seek_ms)(uint32_t ms);
    int (*state)(void); /* AUDIO */
    bool (*finished)(void);
    uint32_t (*pos_ms)(void);
    uint32_t (*len_ms)(void);
    const char *(*codec)(void); /* "WAV", "MIDI" */
    const char *(*info)(void);  /* "22050 Hz, 8-bit mono" */
    const char *(*file)(void);
    int (*level)(void);
    const char *const *(*extensions)(void);
} app_sound_api_t;

typedef struct {
    uint32_t size;
    void (*set_text)(const char *text, int len);
    int (*history_count)(void);
    const char *(*history_text)(int index);
    int (*history_current)(void);

    bool (*set_image)(int w, int h, const uint8_t *pix, int stride,
                      const uint8_t (*pal)[3]);
    int (*kind)(void);
    const char *(*text)(void);
    const clip_image_t *(*image)(void);
    int (*history_kind)(int index);
    const clip_image_t *(*history_image)(int index);
    bool (*history_use)(int index);
    void (*history_remove)(int index);
    void (*history_clear)(void);
} app_clip_api_t;

typedef struct {
    uint32_t size;
    const char *(*open)(const char *path, bmp_info_t *bi);
    uint32_t (*work_size)(const bmp_info_t *bi, const bmp_target_t *t);
    bmp_reader_t *(*begin)(const char *path, const bmp_info_t *bi,
                           const bmp_target_t *t, uint8_t *out, int out_w,
                           int out_h, int stride, void *work);
    int (*rows)(bmp_reader_t *r, int n);
    const char *(*error)(const bmp_reader_t *r);
    const char *(*save)(const char *path, const uint8_t *pix, int w, int h,
                        int stride, const uint8_t (*pal)[3], int colors);
} app_bmp_api_t;

/* The network (API size 14): DNS and TCP, none of it waits (network/
 * net.h, network/dns.h: the same names in an app). Look up a name with
 * dns_start and dns_poll it every frame; tcp_open a connection and watch
 * tcp_state (TCP_ESTABLISHED: talk; tcp_was_reset: refused or cut);
 * tcp_write and tcp_recv take what fits now. tcp_close closes it in the
 * background. An app uses only its own connections; those it still has
 * when it ends are cut. */
typedef struct app_net_api {
    uint32_t size;
    bool (*ready)(void); /* a network card and an address */
    int (*resolve_start)(const char *host);
    int (*resolve_poll)(int lookup, uint8_t ip[4]);
    void (*resolve_cancel)(int lookup);
    int (*tcp_open)(const uint8_t ip[4], uint16_t port);
    int (*tcp_state)(int sock);
    bool (*tcp_was_reset)(int sock);
    int (*tcp_write)(int sock, const uint8_t *data, uint16_t len);
    int (*tcp_recv)(int sock, uint8_t *buf, uint16_t maxlen);
    uint16_t (*tcp_available)(int sock);
    uint16_t (*tcp_pending)(int sock);
    void (*tcp_close)(int sock);
    void (*tcp_abort)(int sock);
} app_net_api_t;

typedef struct app_image_api {
    uint32_t size;
    int (*kind)(const uint8_t *b, uint32_t n);
    const char *(*info)(const uint8_t *b, uint32_t n, int *w, int *h);
    const char *(*decode)(const uint8_t *b, uint32_t n, uint8_t *out, int dw,
                          int dh, int stride, const image_target_t *t);
} app_image_api_t;

typedef struct app_sys_api {
    uint32_t size;

    fat_vol_t *drives;               /* g_drives */
    const char *const *drive_paths;  /* g_drive_paths */
    uint32_t *fs_rev;                /* g_fs_rev */
    const bool *setup_mode;          /* g_setup_mode */
    os_config_t *cfg;                /* g_cfg */
    const int *video_mode;           /* g_video_mode */
    const fdd_format_t *fdd_formats; /* FDD_FORMATS */
    const char *const *printer_types;
    /* hard disks */
    const ata_disk_t *(*ata_unit)(uint8_t unit);
    int (*ata_unit_count)(void);
    const char *(*ata_place_name)(const ata_disk_t *d);
    bool (*ata_read_sectors)(uint8_t unit, uint32_t lba, uint8_t n, void *b);
    bool (*ata_write_sectors)(uint8_t unit, uint32_t lba, uint8_t n,
                              const void *b);
    /* partitions and volumes */
    int (*fs_list_partitions)(uint8_t unit, fs_part_t *out, int max);
    bool (*fs_part_is_fat)(uint8_t type);
    const char *(*fs_part_type_name)(uint8_t type);
    bool (*fs_drive_mounted)(uint8_t d);
    bool (*fs_mount_drive)(uint8_t d);
    void (*fs_unmount)(uint8_t d);
    void (*fs_unmount_unit)(uint8_t unit);
    void (*fs_rescan_volumes)(void);
    uint8_t (*fs_hd_drive)(int index);
    uint8_t (*fs_hd_find)(uint8_t unit, uint32_t lba);
    bool (*fs_hd_where)(uint8_t d, uint8_t *unit, uint32_t *lba,
                        uint32_t *sectors);
    bool (*fs_is_hd)(uint8_t d);
    const char *(*fs_drive_label)(uint8_t d);
    bool (*fs_get_usage_drive)(uint8_t d, uint32_t *total, uint32_t *used);
    void (*fs_usage_invalidate)(uint8_t d);
    void (*fs_disk_busy)(int src_unit, int dst_unit, uint8_t floppies);
    void (*fs_volume_readonly)(uint8_t d);
    bool (*fs_read_sector)(uint8_t d, uint32_t lba, void *buf);
    bool (*fs_read_sectors)(uint8_t d, uint32_t lba, int n, void *buf);
    bool (*fs_write_sector)(uint8_t d, uint32_t lba, const void *buf);
    /* files */
    bool (*fs_find)(const char *path, dir_entry_t *out);
    bool (*fs_open)(const char *path, fat_file_t *f);
    bool (*fs_create)(const char *path, fat_file_t *f);
    int (*fs_read)(fat_file_t *f, void *buf, int len);
    int (*fs_write)(fat_file_t *f, const void *buf, int len);
    bool (*fs_close)(fat_file_t *f);
    bool (*fs_delete)(const char *path);
    bool (*fs_resolve_dir)(const char *path, uint8_t *d, uint16_t *cluster);
    /* the FAT */
    uint16_t (*fat_get)(uint8_t d, uint16_t c);
    bool (*fat_set)(uint8_t d, uint16_t c, uint16_t v);
    uint16_t (*fat_alloc)(uint8_t d);
    void (*fat_free_chain)(uint8_t d, uint16_t c);
    void (*fat_cache_drop)(uint8_t d);
    uint32_t (*fat_cluster_to_lba)(uint8_t d, uint16_t c);
    /* floppies */
    bool (*fdd_is_present)(uint8_t u);
    int (*fdd_drive_kind)(uint8_t u);
    int (*fdd_drive_formats)(uint8_t u, int out[FDD_MAX_FORMATS]);
    int (*fdd_media)(uint8_t u);
    int (*fdd_detect)(uint8_t u);
    uint32_t (*fdd_total_sectors)(uint8_t u);
    bool (*fdd_write_protected)(uint8_t u);
    bool (*fdd_read_sector)(uint8_t u, uint32_t lba, void *buf);
    bool (*fdd_write_sector)(uint8_t u, uint32_t lba, const void *buf);
    bool (*fdd_flush)(uint8_t u);
    void (*fdd_set_media)(uint8_t u, int media);
    void (*fdd_forget_media)(uint8_t u);
    bool (*fdd_take_change)(uint8_t u);
    bool (*fdd_format_track)(uint8_t u, uint8_t cyl, uint8_t head);
    bool (*fdformat_begin)(fdformat_t *f, uint8_t d, int media,
                           const char *label, bool quick);
    int (*fdformat_step)(fdformat_t *f);

    const char *(*inst_change_parts)(uint8_t d, const char *zip,
                                     const inst_part_t *parts, int n,
                                     const bool *want, inst_progress_fn cb,
                                     void *user);
    const char *(*inst_copy_files_parts)(uint8_t d, const char *kernel,
                                         const char *zip,
                                         const inst_part_t *parts, int n,
                                         const bool *want, inst_progress_fn cb,
                                         void *user);
    const char *(*inst_erase)(uint8_t unit, inst_progress_fn cb, void *user);
    const char *(*inst_erase_label)(uint8_t unit, const char *label,
                                    inst_progress_fn cb, void *user);
    const char *(*inst_format_volume)(uint8_t unit, uint32_t lba,
                                      uint32_t sectors, const char *label,
                                      inst_progress_fn cb, void *user);
    bool (*inst_part_installed)(uint8_t d, const inst_part_t *p);
    void (*inst_probe)(uint8_t unit, inst_disk_t *out);
    void (*inst_probe_volume)(uint8_t unit, const fs_part_t *p,
                              inst_disk_t *out);
    bool (*inst_read_network)(uint8_t d);
    int (*inst_read_parts)(const char *inf, inst_part_t *parts, int max);
    const char *(*inst_write_boot_at)(uint8_t unit, uint32_t lba, int video);
    const char *(*inst_write_network)(uint8_t d, bool on);
    const char *(*inst_write_settings)(uint8_t d, const inst_settings_t *set);
    const char *(*users_name_problem)(const char *name);
    const char *(*users_write_first)(const char *root, const char *name,
                                     const char *password);
    /* the screen modes */
    int (*video_mode_of)(int size, int colors);
    bool (*video_mode_allowed)(int mode);
    const char *(*video_mode_name)(int mode);
    const char *(*video_mode_reason)(int mode);
    /* the desktop, the machine */
    void (*refresh_apps_menu)(void);
    void (*desktop_fs_set_dirty)(void);
    void (*present)(void); /* the screen drawn now */
    void (*busy)(void);    /* still working: not "not responding" */
    void (*restart)(void); /* the restart animation */
} app_sys_api_t;

typedef struct os_api {
    uint32_t version;
    uint32_t size;

    void *(*kmalloc)(uint32_t n);
    void (*kfree)(void *p);
    uint32_t (*time_millis)(void);

    window *(*wm_register)(const window_spec_t *spec);
    void (*wm_unregister)(window *w);
    void (*wm_focus)(window *w);
    void (*reserved0)(void);

    void (*draw_dot)(int x, int y, unsigned char c);
    void (*draw_line)(int x0, int y0, int x1, int y1, unsigned char c);
    void (*draw_rect)(int x, int y, int w, int h, unsigned char c);
    void (*fill_rect)(int x, int y, int w, int h, unsigned char c);
    void (*draw_char)(int x, int y, char ch, unsigned char c, int size);
    void (*draw_string)(int x, int y, const char *s, unsigned char c, int size);

    const mousevar *mouse;

    void (*quit_self)(void *state);

    const ui_api_t *ui;
    const keyboardvar *kb;

    int (*file_read)(const char *path, void *buf, int max);
    bool (*file_write)(const char *path, const void *buf, int len);
    int (*snprintf)(char *dst, size_t n, const char *fmt, ...);

    bool (*prefs_get)(const char *key, char *out, int sz);
    int (*prefs_get_int)(const char *key, int def);
    bool (*prefs_set)(const char *key, const char *value);
    bool (*prefs_set_int)(const char *key, int value);

    void (*set_lazy)(window *w, bool on);
    void (*invalidate)(window *w);
    void (*draw_pixels)(int x, int y, int w, int h, const uint8_t *src,
                        int stride);
    void (*draw_text_n)(int x, int y, const char *s, int n, unsigned char c,
                        int size);
    int (*text_width)(const char *s, int size);
    int (*font_height)(int size);
    void *(*mem_copy)(void *dst, const void *src, size_t n);
    void *(*mem_set)(void *dst, int c, size_t n);
    /* the user's Settings > Speed */
    uint32_t (*speed_flags)(void);
    int (*frame_ms)(void);

    menu *(*submenu)(menu *m, const char *label);

    int (*list_dir)(const char *dir, app_dirent_t *out, int max);
    bool (*file_info)(const char *path, app_dirent_t *out);
    bool (*make_dir)(const char *path);
    bool (*remove)(const char *path);
    bool (*rename)(const char *path, const char *new_name);

    void *(*active_state)(void);
    bool (*open_request)(char *path, int sz);
    void (*screen_size)(int *w, int *h);
    bool (*window_focused)(const window *w);
    control *(*focused_control)(const window *w);
    bool (*classic_fonts)(void);

    int (*file_read_at)(const char *path, uint32_t offset, void *buf, int max);
    bool (*file_append)(const char *path, const void *buf, int len);
    void (*print)(window *owner, const print_doc_t *doc); /* print dialog */
    const app_time_api_t *time;
    const app_sound_api_t *sound;
    const app_clip_api_t *clip;

    const joyvar *joy;

    int (*screen_palette)(uint8_t (*rgb)[3], int max);
    bool (*set_screen_color)(int index, uint8_t r, uint8_t g, uint8_t b);
    int (*palette256)(uint8_t (*rgb)[3], int max);

    const app_bmp_api_t *bmp;

    void (*pointer)(int shape);

    const struct app_net_api *net;
    int (*font_glyph)(int size, unsigned char c, uint8_t rows[8], int *w);
    const uint16_t *(*codepage)(void);

    const struct app_image_api *image;
    void (*open_path)(const char *path);
    bool (*reveal_path)(const char *path);
    const app_sys_api_t *sys;
} os_api_t;

/* api->list_dir / file_info */
#define APP_NAME_MAX 63
#define APP_PATH_MAX 511
#define APP_ATTR_READONLY 0x01
#define APP_ATTR_HIDDEN 0x02
#define APP_ATTR_SYSTEM 0x04
#define APP_ATTR_DIR 0x10

/* api->pointer: the shape for this frame, while the app is
 * in front and the mouse over its window. lib/selbox.h picks them for a
 * selection box. */
#define APP_POINTER_ARROW 0
#define APP_POINTER_HAND 1
#define APP_POINTER_CROSS 2
#define APP_POINTER_TEXT 3      /* the I-beam: text can be typed or picked */
#define APP_POINTER_MOVE 4      /* four arrows: something can be moved */
#define APP_POINTER_SIZE_NWSE 5 /* resize: top left - bottom right */
#define APP_POINTER_SIZE_NESW 6 /* resize: top right - bottom left */
#define APP_POINTER_SIZE_WE 7   /* resize: left - right */
#define APP_POINTER_SIZE_NS 8   /* resize: up - down */

/* api->set_screen_color */
#define APP_COLOR_CUSTOM 248
#define APP_COLORS_CUSTOM 8

/* api->speed_flags() */
#define SPEED_LOW_END (1u << 0)  /* the "Low-end machine" preset is on   */
#define SPEED_NO_ANIM (1u << 1)  /* no animations (reduce motion)        */
#define SPEED_OUTLINE (1u << 2)  /* outline move/resize                  */
#define SPEED_NO_BLINK (1u << 3) /* carets / cursors don't blink         */
#define SPEED_NO_TIPS (1u << 4)  /* no tooltips                          */

#endif
