// Copyright (c) 2026 @drclcomputers. All rights reserved.
//
// This work is licensed under the terms of the MIT license.
// For a copy, see <https://opensource.org/licenses/MIT>.

#ifndef OS_USERS_H
#define OS_USERS_H

/*
 * Users: profiles, as Windows 95 had them. Each one has their own desktop,
 * app settings (/PREFS), wallpaper, colours, mouse, volume, screen saver
 * and clock look; the screen, the network, the printer and the start-up
 * settings are the computer's. A password (optional) keeps others out of
 * the login screen only: every app runs in ring 0 and FAT has no owners,
 * so it is not security.
 *
 * /SYSTEM/USERS.INI, a line each: name|A|hash (A: an administrator, -:
 * not; hash: 8 hex digits, empty: no password). The first one is the
 * user made at install: their desktop and settings are /DESKTOP, /PREFS
 * and ASMOS.CFG. The others' are in /USERS/<name> (fs_set_profile makes
 * "/DESKTOP" and "/PREFS" lead there), with their USER.CFG. Everyone's
 * picture (optional): /USERS/<name>/PICTURE.BMP (a BMP, GIF or JPEG).
 *
 * No USERS.INI (an older ASMOS): one administrator, "Admin", no password.
 */

#include "lib/core.h"

#define USERS_MAX 8
#define USER_NAME_MAX 15
#define USERS_FILE "/SYSTEM/USERS.INI"
#define USERS_DIR "/USERS"

typedef struct {
    char name[USER_NAME_MAX + 1];
    bool admin;
    char hash[9];
} user_t;

void users_init(void); /* reads USERS.INI */
int users_count(void);
const user_t *users_get(int i);
int users_find(const char *name); /* any case; -1: no one */
int users_current(void);          /* -1: no one logged on */
const user_t *users_me(void);     /* NULL: no one */
/* the one logged on is an administrator (no one logged on: true, as at
 * start-up in the text shell) */
bool users_is_admin(void);
bool users_check(int i, const char *password);
/* at start-up: more than one user, or a password */
bool users_needs_login(void);

/* their profile, their settings */
void users_log_on(int i);
void users_log_off(void);
extern void (*g_users_changed)(void);

const char *users_add(const char *name, const char *password, bool admin);
const char *users_remove(int i);
const char *users_rename(int i, const char *name);
const char *users_set_password(int i, const char *password);
const char *users_set_admin(int i, bool admin);
const char *users_set_picture(int i, const char *path);
void users_picture_path(int i, char *out, int sz);
bool users_has_picture(int i);
/* a name a user may have: NULL, else why not */
const char *users_name_problem(const char *name);

const char *users_write_first(const char *drive_root, const char *name,
                              const char *password);

#endif
