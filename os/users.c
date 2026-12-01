// Copyright (c) 2026 @drclcomputers. All rights reserved.
//
// This work is licensed under the terms of the MIT license.
// For a copy, see <https://opensource.org/licenses/MIT>.

#include "os/users.h"

#include "config/runtime_config.h"
#include "fs/fs.h"
#include "lib/string.h"
#include "os/os.h"

static user_t s_users[USERS_MAX];
static int s_count;
static int s_me = -1;

void (*g_users_changed)(void);

// the password
static void hash_of(const char *pw, char out[9]) {
    uint32_t h = 2166136261u;
    for (int r = 0; r < 1024; r++) {
        for (const char *p = "ASMOS:"; *p; p++)
            h = (h ^ (uint8_t)*p) * 16777619u;
        for (const char *p = pw; *p; p++)
            h = (h ^ (uint8_t)*p) * 16777619u;
        h = (h ^ (uint8_t)r) * 16777619u;
    }
    snprintf(out, 9, "%08X", (unsigned)h);
}

// the file
static void defaults(void) {
    memset(s_users, 0, sizeof(s_users));
    strlcpy(s_users[0].name, "Admin", sizeof(s_users[0].name));
    s_users[0].admin = true;
    s_count = 1;
}

/* "name|A|hash" */
static bool parse_line(char *l, user_t *u) {
    char *bar1 = strchr(l, '|');
    if (!bar1)
        return false;
    *bar1 = 0;
    char *bar2 = strchr(bar1 + 1, '|');
    if (bar2)
        *bar2 = 0;
    memset(u, 0, sizeof(*u));
    strlcpy(u->name, l, sizeof(u->name));
    u->admin = bar1[1] == 'A';
    if (bar2 && strlen(bar2 + 1) == 8)
        strlcpy(u->hash, bar2 + 1, sizeof(u->hash));
    return u->name[0] != 0;
}

static bool read_file(const char *path) {
    fat_file_t f;
    if (!fs_open(path, &f))
        return false;
    char buf[USERS_MAX * 40 + 64];
    int n = fs_read(&f, buf, (int)sizeof(buf) - 1);
    fs_close(&f);
    if (n <= 0)
        return false;
    buf[n] = 0;
    int count = 0;
    char *l = buf;
    while (*l && count < USERS_MAX) {
        char *end = l;
        while (*end && *end != '\n' && *end != '\r')
            end++;
        char keep = *end;
        *end = 0;
        if (*l && parse_line(l, &s_users[count]))
            count++;
        l = keep ? end + 1 : end;
    }
    if (!count)
        return false;
    s_count = count;
    s_users[0].admin = true;
    return true;
}

static bool write_file(const char *path, const user_t *u, int count) {
    char buf[USERS_MAX * 40 + 64];
    int len = 0;
    for (int i = 0; i < count; i++)
        len += snprintf(buf + len, sizeof(buf) - (size_t)len, "%s|%c|%s\r\n",
                        u[i].name, u[i].admin ? 'A' : '-', u[i].hash);
    /* the folder: /SYSTEM (or /HDB/SYSTEM) */
    char dir[FS_PATH_SZ];
    strlcpy(dir, path, sizeof(dir));
    char *slash = strrchr(dir, '/');
    if (slash && slash != dir) {
        *slash = 0;
        dir_entry_t de;
        if (!fs_find(dir, &de))
            fs_mkdir(dir);
    }
    dir_entry_t de;
    if (fs_find(path, &de))
        fs_delete(path);
    fat_file_t f;
    if (!fs_create(path, &f))
        return false;
    int w = fs_write(&f, buf, len);
    fs_close(&f);
    fs_set_hidden(path, true);
    return w == len;
}

static bool save(void) {
    if (g_setup_mode)
        return false;
    return write_file(USERS_FILE, s_users, s_count);
}

static void profile_dir(int i, char *out, int sz) {
    snprintf(out, (size_t)sz, USERS_DIR "/%s", s_users[i].name);
}

/* /USERS and /USERS/<name> */
static bool make_profile(int i) {
    dir_entry_t de;
    if (!fs_find(USERS_DIR, &de)) {
        if (!fs_mkdir(USERS_DIR))
            return false;
    }
    char p[FS_PATH_SZ];
    profile_dir(i, p, sizeof(p));
    return fs_find(p, &de) || fs_mkdir(p);
}

/* /DESKTOP, /PREFS, /DOWNLOADS: whose they are now (/USERS/<name>/...) */
static void use_profile(int i) {
    char p[FS_PATH_SZ];
    make_profile(i);
    profile_dir(i, p, sizeof(p));
    fs_set_profile(p);
}

// asking
void users_init(void) {
    defaults();
    if (!read_file(USERS_FILE))
        defaults();
    s_me = -1;
    if (g_setup_mode)
        return;
    use_profile(0);
}

int users_count(void) { return s_count; }
const user_t *users_get(int i) {
    return i >= 0 && i < s_count ? &s_users[i] : NULL;
}
int users_find(const char *name) {
    if (!name)
        return -1;
    for (int i = 0; i < s_count; i++)
        if (!strcasecmp(s_users[i].name, name))
            return i;
    return -1;
}
int users_current(void) { return s_me; }
const user_t *users_me(void) { return users_get(s_me); }
bool users_is_admin(void) { return s_me < 0 || s_users[s_me].admin; }

bool users_check(int i, const char *password) {
    if (i < 0 || i >= s_count)
        return false;
    if (!s_users[i].hash[0])
        return !password || !password[0];
    char h[9];
    hash_of(password ? password : "", h);
    return !strcmp(h, s_users[i].hash);
}

bool users_needs_login(void) { return s_count > 1 || s_users[0].hash[0] != 0; }

// logging on and off
void users_log_on(int i) {
    if (i < 0 || i >= s_count)
        return;
    s_me = i;
    use_profile(i);

    char p[FS_PATH_SZ];
    profile_dir(i, p, sizeof(p));
    strlcat(p, "/USER.CFG", sizeof(p));
    dir_entry_t de;
    cfg_load_user(i == 0 && !fs_find(p, &de) ? NULL : p);
    if (g_users_changed)
        g_users_changed();
}

void users_log_off(void) {
    s_me = -1;
    use_profile(0);
    cfg_load_user(NULL);
}

// changing
const char *users_name_problem(const char *name) {
    int n = name ? (int)strlen(name) : 0;
    if (!n)
        return "Type a name.";
    if (n > USER_NAME_MAX)
        return "A name is 15 characters at most.";
    if (name[0] == ' ' || name[n - 1] == ' ')
        return "A name can't start or end with a space.";
    for (int k = 0; k < n; k++) {
        char c = name[k];
        if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
              (c >= '0' && c <= '9') || c == ' ' || c == '_' || c == '-'))
            return "A name has letters, digits, spaces, _ and - only.";
    }
    return NULL;
}

const char *users_add(const char *name, const char *password, bool admin) {
    const char *e = users_name_problem(name);
    if (e)
        return e;
    if (users_find(name) >= 0)
        return "There is a user with that name already.";
    if (s_count >= USERS_MAX)
        return "There can be 8 users at most.";
    user_t *u = &s_users[s_count];
    memset(u, 0, sizeof(*u));
    strlcpy(u->name, name, sizeof(u->name));
    u->admin = admin;
    if (password && password[0])
        hash_of(password, u->hash);
    s_count++;
    if (!make_profile(s_count - 1) || !save()) {
        s_count--;
        return "Could not write to the disk.";
    }
    return NULL;
}

const char *users_remove(int i) {
    if (i <= 0 || i >= s_count)
        return "The first user (made at install) stays.";
    if (i == s_me)
        return "You can't remove yourself while logged on.";
    char p[FS_PATH_SZ];
    profile_dir(i, p, sizeof(p));
    user_t gone = s_users[i];
    for (int k = i; k < s_count - 1; k++)
        s_users[k] = s_users[k + 1];
    s_count--;
    if (s_me > i)
        s_me--;
    if (!save()) {
        for (int k = s_count; k > i; k--)
            s_users[k] = s_users[k - 1];
        s_users[i] = gone;
        s_count++;
        if (s_me >= i)
            s_me++;
        return "Could not write to the disk.";
    }
    dir_entry_t de;
    if (fs_find(p, &de))
        fs_rm_rf(p);
    return NULL;
}

const char *users_rename(int i, const char *name) {
    if (i < 0 || i >= s_count)
        return "No such user.";
    const char *e = users_name_problem(name);
    if (e)
        return e;
    int other = users_find(name);
    if (other >= 0 && other != i)
        return "There is a user with that name already.";
    char old[FS_PATH_SZ];
    profile_dir(i, old, sizeof(old));
    user_t was = s_users[i];
    strlcpy(s_users[i].name, name, sizeof(s_users[i].name));
    dir_entry_t de;
    if (fs_find(old, &de) && strcmp(was.name, name) && !fs_rename(old, name)) {
        s_users[i] = was;
        return "Could not rename the user's folder.";
    }
    if (!save()) {
        s_users[i] = was;
        return "Could not write to the disk.";
    }
    if (i == s_me || (s_me < 0 && i == 0))
        use_profile(i);
    return NULL;
}

const char *users_set_password(int i, const char *password) {
    if (i < 0 || i >= s_count)
        return "No such user.";
    char was[9];
    strlcpy(was, s_users[i].hash, sizeof(was));
    if (password && password[0])
        hash_of(password, s_users[i].hash);
    else
        s_users[i].hash[0] = 0;
    if (!save()) {
        strlcpy(s_users[i].hash, was, sizeof(s_users[i].hash));
        return "Could not write to the disk.";
    }
    return NULL;
}

const char *users_set_admin(int i, bool admin) {
    if (i < 0 || i >= s_count)
        return "No such user.";
    if (i == 0 && !admin)
        return "The first user (made at install) is always an administrator.";
    if (i == s_me && !admin)
        return "You can't take that away from yourself.";
    s_users[i].admin = admin;
    if (!save()) {
        s_users[i].admin = !admin;
        return "Could not write to the disk.";
    }
    return NULL;
}

void users_picture_path(int i, char *out, int sz) {
    if (i < 0 || i >= s_count) {
        out[0] = 0;
        return;
    }
    snprintf(out, (size_t)sz, USERS_DIR "/%s/PICTURE.BMP", s_users[i].name);
}

bool users_has_picture(int i) {
    char p[FS_PATH_SZ];
    dir_entry_t de;
    users_picture_path(i, p, sizeof(p));
    return p[0] && fs_find(p, &de);
}

const char *users_set_picture(int i, const char *path) {
    if (i < 0 || i >= s_count)
        return "No such user.";
    char p[FS_PATH_SZ];
    users_picture_path(i, p, sizeof(p));
    dir_entry_t de;
    if (!path || !path[0]) {
        if (fs_find(p, &de))
            fs_delete(p);
        return NULL;
    }
    if (!fs_find(path, &de) || (de.attr & ATTR_DIRECTORY))
        return "That picture isn't there.";
    if (de.file_size > 65536)
        return "Pick a small picture (64 KB at most).";
    if (!make_profile(i))
        return "Could not write to the disk.";
    if (!strcasecmp(path, p))
        return NULL;
    if (fs_find(p, &de))
        fs_delete(p);
    return fs_copy_file(path, p) ? NULL : "Could not copy the picture.";
}

// Setup
const char *users_write_first(const char *drive_root, const char *name,
                              const char *password) {
    const char *e = users_name_problem(name);
    if (e)
        return e;
    user_t u;
    memset(&u, 0, sizeof(u));
    strlcpy(u.name, name, sizeof(u.name));
    u.admin = true;
    if (password && password[0])
        hash_of(password, u.hash);
    char path[FS_PATH_SZ];
    snprintf(path, sizeof(path), "%s" USERS_FILE, drive_root ? drive_root : "");
    return write_file(path, &u, 1) ? NULL : "could not write the users file";
}
