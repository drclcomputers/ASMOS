// Copyright (c) 2026 @drclcomputers. All rights reserved.
//
// This work is licensed under the terms of the MIT license.
// For a copy, see <https://opensource.org/licenses/MIT>.

#ifndef WV_H
#define WV_H

#ifdef WV_SIM
#include "fonts/fonts.h"
#include "lib/core.h"
#include "ui/controls.h"
#include "ui/window.h"
#else
#include "extapps/shim.h"
#endif

#define WV_URL 400                     /* a URL, at most */
#define WV_HTML_MAX (160u * 1024u)     /* a page, at most */
#define WV_IMG_FILE_MAX (192u * 1024u) /* a picture's file, at most */
#define WV_IMG_PIX_MAX (96u * 1024u)   /* a picture on the page, at most */
#define WV_IMAGES 48                   /* pictures on a page */
#define WV_FORMS 16
#define WV_HISTORY 24
#define WV_FIELD_TEXT 128 /* what a field holds */

// URLs
enum { SCH_HTTP, SCH_HTTPS, SCH_GOPHER, SCH_FTP, SCH_FILE, SCH_ABOUT };

typedef struct {
    bool https;
    int scheme;
    char user[32], pass[32];
    char host[80];
    uint16_t port;
    char path[WV_URL];
} wv_url_t;

bool url_split(const char *url, wv_url_t *u);
void url_join(const char *base, const char *rel, char *out, int sz);
int url_encode(const char *in, char *out, int sz);
void url_decode(char *s, bool plus);

// fetching
enum { F_IDLE, F_DNS, F_CONNECT, F_SEND, F_RECV, F_DONE, F_FAILED };

typedef struct {
    int state;
    char url[WV_URL];
    int dns, sock;
    uint8_t ip[4];
    uint16_t port;  /* where it connects */
    uint32_t since; /* ms: when the step began, or data last came */
    char *req;
    int req_len, req_sent;
    char *post;
    int post_len;

    char head[2048];
    int head_len;
    bool head_done;
    int status;
    char ctype[48];
    char charset[24];
    char location[WV_URL];
    bool chunked;
    int32_t clen;
    int chunk_left, chunk_st;
    char chunk_line[20];
    int chunk_line_len;
    uint8_t *body;
    uint32_t len, cap, max;
    bool truncated;
    int redirects;
    char err[96];
    int scheme;

    bool may_download;
    bool save_any; /* Save Link As */
    bool download;
    char save[96];  /* the file, once it has one */
    uint32_t total; /* bytes that came */
    bool save_failed;

    char gtype;
    int data; /* ftp: the data connection */
    int fstep;
    char fline[256];
    int fline_len, fmulti, fcode;
    bool fdir, data_done, ctl_done;
} wv_fetch_t;

#define DL_HOLD (32u * 1024u)

typedef struct {
    char proxy[80];
} wv_net_cfg_t;
extern wv_net_cfg_t g_wv_net;

void fetch_start(wv_fetch_t *f, const char *url, const char *post, int post_len,
                 uint32_t max);
int fetch_step(wv_fetch_t *f);
void fetch_free(wv_fetch_t *f);
void fetch_status(const wv_fetch_t *f, char *out, int sz);
bool fetch_save_to(wv_fetch_t *f, const char *path);

typedef struct {
    char *p;
    uint32_t n, cap;
} buf_t;

void bput_n(buf_t *b, const char *s, uint32_t n);
void bput(buf_t *b, const char *s);
void bput_text(buf_t *b, const char *s, int n); /* < > & " as entities */
void bput_url(buf_t *b, const char *s, int n);  /* what would break: %xx */

#define WV_BOOKMARKS "/PREFS/WVBOOK.TXT"
#define WV_VISITS "/PREFS/WVHIST.TXT"
#define WV_DOWNLOADS "/PREFS/WVDOWN.TXT"

bool list_bookmark(const char *url, const char *title);
void list_visit(const char *url, const char *title);
void list_download(char state, const char *path, const char *url, uint32_t size,
                   const char *why);
char *list_page(const char *url, uint32_t *len, char *show_at, int sz);

const wv_fetch_t *wv_download(const char **name);
void wv_download_stop(void);

// gopher and ftp
void fetch_keep(wv_fetch_t *f, const uint8_t *b, uint32_t n);
void fetch_fail(wv_fetch_t *f, const char *why);
void fetch_headed(wv_fetch_t *f);
bool gopher_request(wv_fetch_t *f, const wv_url_t *u, char *out, int sz);
void gopher_done(wv_fetch_t *f);
extern char *(*g_wv_about)(const char *url, uint32_t *len, char *show_at,
                           int sz);

const char *wv_ctype(const char *path);
void ftp_begin(wv_fetch_t *f);
void ftp_step(wv_fetch_t *f);
void ftp_free(wv_fetch_t *f);

// characters and fonts
/* the next character of text (UTF-8, or else Windows-1252): its code
 * point; *i moves past it */
uint32_t txt_next(const char *s, uint32_t len, uint32_t *i);
/* a code point as the code page's bytes (a byte, or a few ASCII ones for
 * what it doesn't have: quotes, dashes, accents dropped...): how many */
int txt_to_cp(uint32_t cp, char out[4]);
/* an entity's code point ("amp", "#38", "#x26"), 0 if unknown */
uint32_t txt_entity(const char *name, int n);
/* a byte of the code page as UTF-8 (forms): how many bytes */
int txt_cp_to_utf8(uint8_t b, char out[4]);

int wv_char_w(int font, int scale, uint8_t c);
int wv_text_w(int font, int scale, const char *s, int n);
int wv_font_h(int font, int scale);
void wv_draw_text(int x, int y, const char *s, int n, uint8_t color, int font,
                  int scale);
/* the same with IF_BOLD (a dot wider) and IF_ITALIC (leaning) */
int wv_char_ws(int font, int scale, int flags, uint8_t c);
int wv_text_ws(int font, int scale, int flags, const char *s, int n);
void wv_draw_styled(int x, int y, const char *s, int n, uint8_t color, int font,
                    int scale, int flags);

// the page
enum { IT_TEXT, IT_BOX, IT_IMAGE, IT_FIELD };
#define IF_UNDER 1
#define IF_STRIKE 2
#define IF_BOLD 4
#define IF_ITALIC 8
#define IF_BULLET 0x80

enum { BUL_DISC, BUL_CIRCLE, BUL_SQUARE };

typedef struct {
    int32_t y;
    int16_t x, w, h;
    uint8_t kind, font, scale, color;
    uint8_t flags;
    int16_t link;
    int16_t ref; /* the picture, or the field */
    uint32_t text;
    uint16_t len;
} wv_item_t;

enum { IMG_WAIT, IMG_LOADING, IMG_DONE, IMG_FAILED };

typedef struct {
    uint32_t src;
    int16_t aw, ah; /* width= height= */
    int16_t w, h;
    uint8_t *pix;
    uint8_t state;
    uint32_t alt; /* alt= */
} wv_image_t;

enum {
    FLD_TEXT,
    FLD_PASSWORD,
    FLD_HIDDEN,
    FLD_SUBMIT,
    FLD_RESET,
    FLD_CHECK,
    FLD_RADIO,
    FLD_SELECT,
    FLD_TEXTAREA
};

typedef struct {
    uint8_t type;
    int8_t form;
    uint32_t name;
    uint32_t initial;
    char value[WV_FIELD_TEXT];
    bool checked;
    int16_t size;
    int16_t rows;

    uint32_t opts;
    int16_t nopt, sel;
} wv_field_t;

typedef struct {
    uint32_t action;
    bool post;
} wv_form_t;

typedef struct {
    uint32_t name;
    int32_t y;
} wv_anchor_t;

typedef struct {
    char *html;
    uint32_t html_len;
    char base[WV_URL];
    char title[96];
    uint8_t bg, fg, link_c, vlink_c;
    int width;
    int32_t height;
    wv_item_t *items;
    int nitems, cap_items;
    char *pool;
    uint32_t pool_len, pool_cap;
    uint32_t *links;
    int nlinks, cap_links;
    wv_image_t images[WV_IMAGES];
    int nimages;
    wv_field_t *fields;
    int nfields, cap_fields;
    wv_form_t forms[WV_FORMS];
    int nforms;
    wv_anchor_t *anchors;
    int nanchors, cap_anchors;
    bool full;
    int16_t max_h;

    bool (*visited)(void *user, const char *url);
    void *user;
} wv_doc_t;

void doc_layout(wv_doc_t *d, int width);
void doc_free(wv_doc_t *d);
static inline const char *doc_str(const wv_doc_t *d, uint32_t off) {
    return d->pool && off < d->pool_len ? d->pool + off : "";
}
/* where #name goes */
int32_t doc_anchor(const wv_doc_t *d, const char *name);
/* the first item at or below y */
int doc_item_at_y(const wv_doc_t *d, int32_t y);
/* a form's fields as a query string, the button submit pressed */
int doc_form_query(const wv_doc_t *d, int form, int submit, char *out, int sz);

// pictures
int img_kind(const uint8_t *b, uint32_t n);
/* its size */
bool img_size(const uint8_t *b, uint32_t n, int *w, int *h);
uint8_t *img_decode(const uint8_t *b, uint32_t n, int dw, int dh, uint8_t bg,
                    const char **why);
/* the screen's colours: once, and when they change */
void img_palette_init(void);
/* the screen's nearest colour to r, g, b (0..255) */
uint8_t img_nearest(int r, int g, int b);

// the app
#define HOME_URL "http://frogfind.com/"
#define VISITED_N 256
#define TOOL_H 17 /* the toolbar's height */

typedef struct {
    char url[WV_URL];
    int32_t scroll;
} hist_t;

typedef struct {
    window *win;
    control *btn[5], *addr, *view, *vs, *status;
    wv_doc_t doc;
    wv_fetch_t page, pic;
    int pic_k;    /* the picture being fetched */
    bool loading; /* the page */
    char url[WV_URL];
    char title[128];
    hist_t hist[WV_HISTORY];
    int nhist, at;
    bool from_history;
    int32_t scroll, want_scroll;
    int hover; /* the link under the mouse */
    int focus; /* the field being typed in */
    char home[WV_URL];
    bool images;
    uint32_t visited[VISITED_N];
    int nvisited;
    bool relayout;
    uint32_t relayout_at;
    char line[160]; /* the status line */
    int laid_w;
    int menu_field;
    uint32_t blink;

    wv_fetch_t dl;
    bool dl_on, dl_asking;
    char dl_name[64];
    int menu_item;

    char frag[64];
    int32_t frag_y;
} wv_state_t;

#endif
