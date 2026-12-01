// Copyright (c) 2026 @drclcomputers. All rights reserved.
//
// This work is licensed under the terms of the MIT license.
// For a copy, see <https://opensource.org/licenses/MIT>.

#include "fs/fs.h"
#include "drivers/ata.h"
#include "drivers/cdrom.h"
#include "drivers/fdd.h"
#include "fs/fat_io.h"
#include "fs/iso9660.h"
#include "fs/netfs.h"
#include "lib/memory.h"
#include "lib/string.h"
#include "lib/time.h"

fat_vol_t g_drives[DRIVE_COUNT];
fat_dir_ctx_t dir_context = {DRIVE_HDA, 0, "/"};

static uint8_t s_current_drive = DRIVE_HDA;

vfs_mount_t g_vfs_mounts[VFS_MOUNT_COUNT] = {
    {"/HDB", DRIVE_HDB}, {"/FDD0", DRIVE_FDD0}, {"/FDD1", DRIVE_FDD1},
    {"/CD0", DRIVE_CD0}, {"/NET0", DRIVE_NET0}, {"/HDC", DRIVE_HDC},
    {"/HDD", DRIVE_HDD}, {"/HDE", DRIVE_HDE},   {"/HDF", DRIVE_HDF},
    {"/HDG", DRIVE_HDG}, {"/HDH", DRIVE_HDH},
};

const char *g_protected_paths[PROTECTED_PATH_COUNT] = {
    "DESKTOP", "/DESKTOP", "HDB",  "FDD0",  "FDD1",   "TRASH",
    "/TRASH",  "CD0",      "NET0", "USERS", "/USERS",
};

const char *g_drive_paths[DRIVE_COUNT] = {
    [DRIVE_HDA] = "/HDA",   [DRIVE_HDB] = "/HDB", [DRIVE_FDD0] = "/FDD0",
    [DRIVE_FDD1] = "/FDD1", [DRIVE_CD0] = "/CD0", [DRIVE_NET0] = "/NET0",
    [DRIVE_HDC] = "/HDC",   [DRIVE_HDD] = "/HDD", [DRIVE_HDE] = "/HDE",
    [DRIVE_HDF] = "/HDF",   [DRIVE_HDG] = "/HDG", [DRIVE_HDH] = "/HDH",
};

// hard disk volumes
static const uint8_t HD_IDS[HD_VOLUMES] = {DRIVE_HDA, DRIVE_HDB, DRIVE_HDC,
                                           DRIVE_HDD, DRIVE_HDE, DRIVE_HDF,
                                           DRIVE_HDG, DRIVE_HDH};

bool fs_is_hd(uint8_t drive_id) { return fs_hd_index(drive_id) >= 0; }

int fs_hd_index(uint8_t drive_id) {
    for (int i = 0; i < HD_VOLUMES; i++)
        if (HD_IDS[i] == drive_id)
            return i;
    return -1;
}

uint8_t fs_hd_drive(int index) {
    return index >= 0 && index < HD_VOLUMES ? HD_IDS[index] : DRIVE_COUNT;
}

typedef struct {
    bool used;
    uint8_t unit;
    uint32_t lba, sectors;
} hd_place_t;
static hd_place_t s_hd[HD_VOLUMES];
static bool s_rescanning;
static int s_lock_src = -1, s_lock_dst = -1; /* fs_disk_busy */
static uint8_t s_lock_fdd;

void fs_disk_busy(int src_unit, int dst_unit, uint8_t floppies) {
    s_lock_src = src_unit;
    s_lock_dst = dst_unit;
    s_lock_fdd = floppies;
}

static uint8_t s_readonly = DRIVE_COUNT;
void fs_volume_readonly(uint8_t drive) { s_readonly = drive; }

static bool busy(uint8_t drive_id, bool write) {
    if (write && drive_id == s_readonly)
        return true;
    if ((drive_id == DRIVE_FDD0 && (s_lock_fdd & 1)) ||
        (drive_id == DRIVE_FDD1 && (s_lock_fdd & 2)))
        return true;
    if (!fs_is_hd(drive_id))
        return false;
    int u = g_drives[drive_id].unit;
    return u == s_lock_dst || (write && u == s_lock_src);
}

bool fs_hd_where(uint8_t drive_id, uint8_t *unit, uint32_t *lba,
                 uint32_t *sectors) {
    int i = fs_hd_index(drive_id);
    if (i < 0 || !s_hd[i].used)
        return false;
    if (unit)
        *unit = s_hd[i].unit;
    if (lba)
        *lba = s_hd[i].lba;
    if (sectors)
        *sectors = s_hd[i].sectors;
    return true;
}

bool path_is_protected(const char *name_or_path) {
    if (!name_or_path)
        return false;
    for (int i = 0; i < PROTECTED_PATH_COUNT; i++)
        if (strcasecmp(name_or_path, g_protected_paths[i]) == 0)
            return true;
    for (int i = 0; i < VFS_MOUNT_COUNT; i++) {
        if (strcasecmp(name_or_path, g_vfs_mounts[i].path) == 0)
            return true;
        if (strcasecmp(name_or_path, g_vfs_mounts[i].path + 1) == 0)
            return true;
    }
    return false;
}

/* On a disk change, unmount immediately and remount on next access */
static bool s_remount[DRIVE_COUNT];

static bool fdd_check_change(uint8_t drive_id) {
    if (!fdd_take_change(drive_id == DRIVE_FDD0 ? 0 : 1))
        return false;
    if (g_drives[drive_id].mounted) {
        fs_unmount(drive_id);
        s_remount[drive_id] = true;
        return false;
    }
    return true;
}

static bool drive_ready(uint8_t drive_id) {
    if (fs_drive_mounted(drive_id))
        return true;
    if (drive_id >= DRIVE_COUNT || !s_remount[drive_id])
        return false;
    s_remount[drive_id] = false;
    return fs_mount_drive(drive_id);
}

bool fs_read_sector(uint8_t drive_id, uint32_t lba, void *buf) {
    if (busy(drive_id, false))
        return false;
    if (fs_is_hd(drive_id))
        return ata_read_sector(g_drives[drive_id].unit,
                               g_drives[drive_id].base_lba + lba, buf);
    switch (drive_id) {
    case DRIVE_FDD0:
    case DRIVE_FDD1:
        for (int k = 0; k < 2; k++) {
            if (fdd_read_sector(drive_id == DRIVE_FDD0 ? 0 : 1, lba, buf))
                return true;
            if (!fdd_check_change(drive_id))
                break;
        }
        return false;
    default:
        return false;
    }
}

bool fs_write_sector(uint8_t drive_id, uint32_t lba, const void *buf) {
    if (busy(drive_id, true))
        return false;
    fat_cache_wrote(drive_id, lba, buf);
    if (fs_is_hd(drive_id))
        return ata_write_sector(g_drives[drive_id].unit,
                                g_drives[drive_id].base_lba + lba, buf);
    switch (drive_id) {
    case DRIVE_FDD0:
    case DRIVE_FDD1:
        for (int k = 0; k < 2; k++) {
            if (fdd_write_sector(drive_id == DRIVE_FDD0 ? 0 : 1, lba, buf))
                return true;
            if (!fdd_check_change(drive_id))
                break;
        }
        return false;
    default:
        return false;
    }
}

bool fs_read_sectors(uint8_t drive_id, uint32_t lba, int count, void *buf) {
    if (count < 1 || count > 128 || busy(drive_id, false))
        return false;
    if (fs_is_hd(drive_id))
        return ata_read_sectors(g_drives[drive_id].unit,
                                g_drives[drive_id].base_lba + lba,
                                (uint8_t)count, buf);
    for (int i = 0; i < count; i++)
        if (!fs_read_sector(drive_id, lba + i, (uint8_t *)buf + i * 512))
            return false;
    return true;
}

bool fs_write_sectors(uint8_t drive_id, uint32_t lba, int count,
                      const void *buf) {
    if (count < 1 || count > 128 || busy(drive_id, true))
        return false;
    if (!fs_is_hd(drive_id)) {
        for (int i = 0; i < count; i++)
            if (!fs_write_sector(drive_id, lba + i,
                                 (const uint8_t *)buf + i * 512))
                return false;
        return true;
    }
    for (int i = 0; i < count; i++)
        fat_cache_wrote(drive_id, lba + i, (const uint8_t *)buf + i * 512);
    return ata_write_sectors(g_drives[drive_id].unit,
                             g_drives[drive_id].base_lba + lba, (uint8_t)count,
                             buf);
}

static fat_vol_t *vol(uint8_t drive_id) { return &g_drives[drive_id]; }

static int sector_run(uint8_t drive_id, uint16_t cluster, uint32_t first,
                      uint32_t want) {
    fat_vol_t *v = vol(drive_id);
    uint32_t spc = v->bpb.sectors_per_cluster;
    uint32_t n = spc - first;
    if (want > 128)
        want = 128;
    while (n < want) {
        uint16_t next = fat_get(drive_id, cluster);
        if (next != (uint16_t)(cluster + 1) || !vol_cluster_active(v, next))
            break;
        cluster = next;
        n += spc;
    }
    return (int)(n < want ? n : want);
}

static uint16_t now_fat_time(void) { return time_from_rtc(); }
static uint16_t now_fat_date(void) { return date_from_rtc(); }

static bool name83_eq(const uint8_t *entry_name, const char *name83) {
    for (int i = 0; i < 11; i++)
        if (entry_name[i] != (uint8_t)name83[i])
            return false;
    return true;
}

static void zero_cluster(uint8_t drive_id, uint16_t cluster) {
    fat_vol_t *v = vol(drive_id);
    if (!vol_cluster_active(v, cluster))
        return;
    uint32_t lba = fat_cluster_to_lba(drive_id, cluster);
    uint8_t zero[512];
    memset(zero, 0, 512);
    for (uint32_t s = 0; s < v->bpb.sectors_per_cluster; s++)
        fs_write_sector(drive_id, lba + s, zero);
}

// directory walking, with long file names
#define ATTR_LFN 0x0F
#define LFN_MAX 20
#define CASE_LOWER_BASE 0x08
#define CASE_LOWER_EXT 0x10

static bool is_lfn(const dir_entry_t *e) {
    return (e->attr & 0x3F) == ATTR_LFN && e->name[0] != DIR_ENTRY_FREE;
}

static uint8_t lfn_checksum(const uint8_t name11[11]) {
    uint8_t sum = 0;
    for (int i = 0; i < 11; i++)
        sum = (uint8_t)(((sum & 1) << 7) + (sum >> 1) + name11[i]);
    return sum;
}

static const uint8_t k_lfn_off[13] = {1,  3,  5,  7,  9,  14, 16,
                                      18, 20, 22, 24, 28, 30};

typedef struct {
    char name[FS_NAME_SZ];
    uint8_t sum;
    uint8_t expect;
    bool done;
    bool too_long;
} lfn_acc;

static void lfn_reset(lfn_acc *a) {
    a->expect = 0;
    a->done = false;
}

static void lfn_feed(lfn_acc *a, const dir_entry_t *e) {
    const uint8_t *r = (const uint8_t *)e;
    uint8_t ord = r[0];
    if (ord & 0x40) {
        int n = ord & 0x3F;
        if (n == 0 || n > LFN_MAX) {
            lfn_reset(a);
            return;
        }
        memset(a->name, 0, sizeof(a->name));
        a->sum = r[13];
        a->expect = (uint8_t)n;
        a->too_long = false;
        a->done = false;
    } else if (!a->expect || ord != a->expect || r[13] != a->sum) {
        lfn_reset(a);
        return;
    }
    int base = (a->expect - 1) * 13;
    for (int k = 0; k < 13; k++) {
        uint16_t c = (uint16_t)(r[k_lfn_off[k]] | (r[k_lfn_off[k] + 1] << 8));
        if (c == 0x0000 || c == 0xFFFF)
            break;
        int pos = base + k;
        if (pos >= FS_NAME_MAX) {
            a->too_long = true;
            continue;
        }
        a->name[pos] = (c >= 0x20 && c < 0x7F) ? (char)c : '_';
    }
    a->expect--;
    a->done = a->expect == 0;
}

/* the long name of the 8.3 entry e, if the pieces before it were its own */
static const char *lfn_take(lfn_acc *a, const dir_entry_t *e) {
    bool ok = a->done && !a->too_long && a->name[0] &&
              a->sum == lfn_checksum((const uint8_t *)e);
    lfn_reset(a);
    return ok ? a->name : NULL;
}

/* the 8.3 name as text */
void fs_entry_name(const dir_entry_t *e, char out[13]) {
    int j = 0;
    bool lb = e->reserved & CASE_LOWER_BASE, le = e->reserved & CASE_LOWER_EXT;
    for (int i = 0; i < 8 && e->name[i] != ' '; i++) {
        char c = (char)(i == 0 && e->name[0] == 0x05 ? 0xE5 : e->name[i]);
        out[j++] = lb ? (char)tolower(c) : c;
    }
    if (e->ext[0] != ' ') {
        out[j++] = '.';
        for (int i = 0; i < 3 && e->ext[i] != ' '; i++)
            out[j++] = le ? (char)tolower(e->ext[i]) : (char)e->ext[i];
    }
    out[j] = '\0';
}

/* Called for every file and folder */
typedef bool (*dir_cb)(uint8_t drive_id, dir_entry_t *entry, const char *lname,
                       uint32_t lba, int idx, void *user);

/* 1: go on; 0: the end of the folder; -1: stopped or a read failed */
static int scan_sector(uint8_t drive_id, uint32_t lba, lfn_acc *a, dir_cb cb,
                       void *user) {
    uint8_t buf[512];
    if (!fs_read_sector(drive_id, lba, buf))
        return -1;
    dir_entry_t *e = (dir_entry_t *)buf;
    for (int i = 0; i < 16; i++) {
        if (e[i].name[0] == DIR_ENTRY_END)
            return 0;
        if (e[i].name[0] == DIR_ENTRY_FREE) {
            lfn_reset(a);
            continue;
        }
        if (is_lfn(&e[i])) {
            lfn_feed(a, &e[i]);
            continue;
        }
        if (e[i].attr & ATTR_VOLUME_ID) {
            lfn_reset(a);
            continue;
        }
        const char *ln = lfn_take(a, &e[i]);
        if (!cb(drive_id, &e[i], ln, lba, i, user))
            return -1;
    }
    return 1;
}

/* the CD */
typedef struct {
    dir_cb cb;
    void *user;
} cd_iter;

static bool cd_iter_cb(dir_entry_t *e, const char *lname, void *user) {
    cd_iter *c = user;
    return c->cb(DRIVE_CD0, e, lname, 0, 0, c->user);
}

static bool net_iter_cb(dir_entry_t *e, const char *lname, void *user) {
    cd_iter *c = user;
    return c->cb(DRIVE_NET0, e, lname, 0, 0, c->user);
}

static bool dir_iterate(uint8_t drive_id, uint16_t dir_cluster, dir_cb cb,
                        void *user) {
    if (drive_id == DRIVE_CD0) {
        cd_iter c = {cb, user};
        return g_drives[DRIVE_CD0].mounted &&
               iso_iterate(dir_cluster, cd_iter_cb, &c);
    }
    if (drive_id == DRIVE_NET0) {
        cd_iter c = {cb, user};
        return g_drives[DRIVE_NET0].mounted &&
               netfs_iterate(dir_cluster, net_iter_cb, &c);
    }
    fat_vol_t *v = vol(drive_id);
    lfn_acc a;
    lfn_reset(&a);
    if (dir_cluster == 0) {
        uint32_t root_sectors = (v->bpb.root_entry_count * 32 + 511) / 512;
        for (uint32_t s = 0; s < root_sectors; s++) {
            int r = scan_sector(drive_id, v->root_lba + s, &a, cb, user);
            if (r <= 0)
                return r == 0;
        }
        return true;
    }
    uint16_t cluster = dir_cluster;
    int safety = 0;
    while (vol_cluster_active(v, cluster) && safety++ < (int)v->cluster_count) {
        uint32_t start_lba = fat_cluster_to_lba(drive_id, cluster);
        for (uint32_t s = 0; s < v->bpb.sectors_per_cluster; s++) {
            int r = scan_sector(drive_id, start_lba + s, &a, cb, user);
            if (r <= 0)
                return r == 0;
        }
        cluster = fat_get(drive_id, cluster);
    }
    return true;
}

/* the n-th sector of a directory */
static bool dir_sector(uint8_t drive_id, uint16_t dir_cluster, uint32_t n,
                       uint32_t *lba) {
    fat_vol_t *v = vol(drive_id);
    if (dir_cluster == 0) {
        uint32_t root_sectors = (v->bpb.root_entry_count * 32 + 511) / 512;
        if (n >= root_sectors)
            return false;
        *lba = v->root_lba + n;
        return true;
    }
    uint16_t c = dir_cluster;
    uint32_t spc = v->bpb.sectors_per_cluster;
    for (uint32_t k = n / spc; k > 0; k--) {
        c = fat_get(drive_id, c);
        if (!vol_cluster_active(v, c))
            return false;
    }
    if (!vol_cluster_active(v, c))
        return false;
    *lba = fat_cluster_to_lba(drive_id, c) + n % spc;
    return true;
}

/* Free a file's long-name entries */
static void lfn_clear(uint8_t drive_id, uint16_t dir_cluster,
                      const char name11[11]) {
    struct {
        uint32_t lba;
        uint8_t idx, sum;
    } run[LFN_MAX];
    int nrun = 0;
    uint8_t buf[512];
    uint32_t lba;
    for (uint32_t n = 0; dir_sector(drive_id, dir_cluster, n, &lba); n++) {
        if (!fs_read_sector(drive_id, lba, buf))
            return;
        dir_entry_t *e = (dir_entry_t *)buf;
        for (int i = 0; i < 16; i++) {
            if (e[i].name[0] == DIR_ENTRY_END)
                return;
            if (e[i].name[0] == DIR_ENTRY_FREE) {
                nrun = 0;
                continue;
            }
            if ((e[i].attr & 0x3F) == ATTR_LFN) {
                if (nrun < LFN_MAX) {
                    run[nrun].lba = lba;
                    run[nrun].idx = (uint8_t)i;
                    run[nrun].sum = ((uint8_t *)&e[i])[13];
                    nrun++;
                }
                continue;
            }
            if (!name83_eq(e[i].name, name11)) {
                nrun = 0;
                continue;
            }

            uint8_t sum = lfn_checksum((const uint8_t *)&e[i]);
            uint8_t sb[512];
            uint32_t have = 0xFFFFFFFF;
            for (int k = 0; k < nrun; k++) {
                if (run[k].sum != sum)
                    continue;
                if (run[k].lba != have) {
                    if (have != 0xFFFFFFFF)
                        fs_write_sector(drive_id, have, sb);
                    if (!fs_read_sector(drive_id, run[k].lba, sb))
                        return;
                    have = run[k].lba;
                }
                sb[run[k].idx * 32] = DIR_ENTRY_FREE;
            }
            if (have != 0xFFFFFFFF)
                fs_write_sector(drive_id, have, sb);
            return;
        }
    }
}

// names
bool fs_long_char_ok(char c) {
    if ((unsigned char)c < 0x20 || (unsigned char)c >= 0x7F)
        return false;
    return !strchr("\\/:*?\"<>|", c);
}

/* Copy name without leading spaces and trailing spaces and dots */
static bool name_trim(const char *in, char out[FS_NAME_SZ]) {
    while (*in == ' ')
        in++;
    if (strcmp(in, ".") == 0 || strcmp(in, "..") == 0) {
        strcpy(out, in);
        return true;
    }
    int n = (int)strlen(in);
    while (n > 0 && (in[n - 1] == ' ' || in[n - 1] == '.'))
        n--;
    if (n == 0 || n > FS_NAME_MAX)
        return false;
    memcpy(out, in, n);
    out[n] = '\0';
    return true;
}

/* fits 8.3 as it is (any case): no long name needed, except for case */
bool fs_name_is_83(const char *n) {
    if (strcmp(n, ".") == 0 || strcmp(n, "..") == 0)
        return true;
    const char *dot = strchr(n, '.');
    int bl = dot ? (int)(dot - n) : (int)strlen(n);
    int el = dot ? (int)strlen(dot + 1) : 0;
    if (bl < 1 || bl > 8 || el > 3 || (dot && el == 0))
        return false;
    for (int i = 0; i < bl; i++)
        if (!fs_name_char_ok(n[i]))
            return false;
    for (int i = 0; i < el; i++)
        if (!fs_name_char_ok(dot[1 + i]))
            return false;
    return true;
}

/* 0: all upper (or no letters), 1: all lower, 2: mixed */
static int part_case(const char *s, int len) {
    bool up = false, lo = false;
    for (int i = 0; i < len; i++) {
        if (s[i] >= 'A' && s[i] <= 'Z')
            up = true;
        if (s[i] >= 'a' && s[i] <= 'z')
            lo = true;
    }
    return up && lo ? 2 : lo ? 1 : 0;
}

/* an 8.3 name keeps all-lower parts in its case flags */
static bool needs_lfn(const char *n, uint8_t *case_flags) {
    *case_flags = 0;
    if (!fs_name_is_83(n))
        return true;
    if (n[0] == '.')
        return false;
    const char *dot = strchr(n, '.');
    int bl = dot ? (int)(dot - n) : (int)strlen(n);
    int cb = part_case(n, bl),
        ce = dot ? part_case(dot + 1, (int)strlen(dot + 1)) : 0;
    if (cb == 2 || ce == 2)
        return true;
    if (cb == 1)
        *case_flags |= CASE_LOWER_BASE;
    if (ce == 1)
        *case_flags |= CASE_LOWER_EXT;
    return false;
}

typedef struct {
    const char *name;
    char n83[12];
    bool is83;
    dir_entry_t *out;
    char *lname_out;
    uint32_t lba;
    int idx;
    bool found;
} lookup_ctx;

static bool lookup_cb(uint8_t drive_id, dir_entry_t *e, const char *lname,
                      uint32_t lba, int idx, void *user) {
    (void)drive_id;
    lookup_ctx *c = user;
    if ((lname && strcasecmp(lname, c->name) == 0) ||
        (c->is83 && name83_eq(e->name, c->n83))) {
        if (c->out)
            *c->out = *e;
        if (c->lname_out) {
            if (lname)
                strcpy(c->lname_out, lname);
            else
                fs_entry_name(e, c->lname_out);
        }
        c->lba = lba;
        c->idx = idx;
        c->found = true;
        return false;
    }
    return true;
}

/* find a file or folder by its long or its 8.3 name */
static bool lookup(uint8_t drive_id, uint16_t dir_cluster, const char *name,
                   dir_entry_t *out, char *lname_out, uint32_t *lba, int *idx) {
    char t[FS_NAME_SZ];
    if (!name_trim(name, t))
        return false;
    lookup_ctx c = {t, {0}, fs_name_is_83(t), out, lname_out, 0, 0, false};
    if (c.is83)
        fs_make_83(t, c.n83);
    dir_iterate(drive_id, dir_cluster, lookup_cb, &c);
    if (c.found) {
        if (lba)
            *lba = c.lba;
        if (idx)
            *idx = c.idx;
    }
    return c.found;
}

bool fs_find_name(uint8_t drive_id, uint16_t dir_cluster, const char *name,
                  dir_entry_t *out) {
    dir_entry_t tmp;
    return lookup(drive_id, dir_cluster, name, out ? out : &tmp, NULL, NULL,
                  NULL);
}

/* The 8.3 alias of a long name */
static bool make_alias(uint8_t drive_id, uint16_t dir_cluster, const char *n,
                       char out83[12]) {
    char base[FS_NAME_SZ], ext[4];
    int bl = 0, el = 0;
    while (*n == '.')
        n++;
    const char *dot = strrchr(n, '.');
    for (const char *p = n; *p && p != dot; p++) {
        char c = *p;
        if (c == ' ' || c == '.')
            continue;
        c = (char)toupper(c);
        base[bl++] = fs_name_char_ok(c) ? c : '_';
    }
    if (dot)
        for (const char *p = dot + 1; *p && el < 3; p++) {
            char c = *p;
            if (c == ' ' || c == '.')
                continue;
            c = (char)toupper(c);
            ext[el++] = fs_name_char_ok(c) ? c : '_';
        }
    if (bl == 0)
        base[bl++] = '_';
    for (int k = 1; k < 100000; k++) {
        char tail[8];
        int tl = snprintf(tail, sizeof(tail), "~%d", k);
        int keep = bl < 8 - tl ? bl : 8 - tl;
        memset(out83, ' ', 11);
        out83[11] = '\0';
        memcpy(out83, base, keep);
        memcpy(out83 + keep, tail, tl);
        memcpy(out83 + 8, ext, el);
        dir_entry_t tmp;
        if (!fs_find_in_dir(drive_id, dir_cluster, out83, &tmp))
            return true;
    }
    return false;
}

// adding entries

/* Put e into a run of free slots, growing the folder when it's full  */
static bool dir_put(uint8_t drive_id, uint16_t dir_cluster, const char *lname,
                    const dir_entry_t *e, uint32_t *out_lba, int *out_idx) {
    fat_vol_t *v = vol(drive_id);
    int len = lname ? (int)strlen(lname) : 0;
    int nl = (len + 12) / 13, total = nl + 1;
    uint8_t buf[512];
    uint32_t lba, start = 0;
    int run = 0;
    bool end = false;

    for (int pass = 0; pass < 2 && run < total; pass++) {
        run = 0;
        end = false;
        for (uint32_t n = 0;
             run < total && dir_sector(drive_id, dir_cluster, n, &lba); n++) {
            if (!fs_read_sector(drive_id, lba, buf))
                return false;
            dir_entry_t *d = (dir_entry_t *)buf;
            for (int i = 0; i < 16 && run < total; i++) {
                if (d[i].name[0] == DIR_ENTRY_END)
                    end = true;
                if (end || d[i].name[0] == DIR_ENTRY_FREE) {
                    if (run++ == 0)
                        start = n * 16 + i;
                } else {
                    run = 0;
                }
            }
        }
        if (run >= total)
            break;
        if (dir_cluster == 0)
            return false;

        uint16_t last = dir_cluster, nx;
        while (vol_cluster_active(v, nx = fat_get(drive_id, last)))
            last = nx;
        uint16_t nc = fat_alloc(drive_id);
        if (nc == 0)
            return false;
        zero_cluster(drive_id, nc);
        fat_set(drive_id, last, nc);
    }
    if (run < total)
        return false;

    uint8_t sum = lfn_checksum((const uint8_t *)e);
    uint32_t have = 0xFFFFFFFF;
    for (int k = 0; k <= total; k++) {
        uint32_t slot = start + k;
        if (!dir_sector(drive_id, dir_cluster, slot / 16, &lba))
            break;
        if (lba != have) {
            if (have != 0xFFFFFFFF && !fs_write_sector(drive_id, have, buf))
                return false;
            if (!fs_read_sector(drive_id, lba, buf))
                return false;
            have = lba;
        }
        uint8_t *r = buf + (slot % 16) * 32;
        if (k == total) {
            if (end)
                r[0] = DIR_ENTRY_END;
            break;
        }
        if (k < nl) {
            int ord = nl - k;
            memset(r, 0, 32);
            r[0] = (uint8_t)(ord | (k == 0 ? 0x40 : 0));
            r[11] = ATTR_LFN;
            r[13] = sum;
            for (int j = 0; j < 13; j++) {
                int pos = (ord - 1) * 13 + j;
                uint16_t c = pos < len    ? (uint8_t)lname[pos]
                             : pos == len ? 0x0000
                                          : 0xFFFF;
                r[k_lfn_off[j]] = (uint8_t)c;
                r[k_lfn_off[j] + 1] = (uint8_t)(c >> 8);
            }
        } else {
            memcpy(r, e, 32);
            *out_lba = lba;
            *out_idx = (int)(slot % 16);
        }
    }
    if (have != 0xFFFFFFFF && !fs_write_sector(drive_id, have, buf))
        return false;
    return true;
}

/* Name e for name */
static bool make_entry(uint8_t drive_id, uint16_t dir_cluster, const char *name,
                       dir_entry_t *e, uint32_t *lba, int *idx) {
    char t[FS_NAME_SZ];
    if (!name_trim(name, t) || strcmp(t, ".") == 0 || strcmp(t, "..") == 0)
        return false;
    for (int i = 0; t[i]; i++)
        if (!fs_long_char_ok(t[i]))
            return false;
    dir_entry_t tmp;
    if (lookup(drive_id, dir_cluster, t, &tmp, NULL, NULL, NULL))
        return false;
    uint8_t cf;
    bool lfn = needs_lfn(t, &cf);
    char n83[12];
    if (lfn) {
        if (!make_alias(drive_id, dir_cluster, t, n83))
            return false;
    } else {
        fs_make_83(t, n83);
    }
    memcpy(e->name, n83, 11);
    e->reserved =
        (uint8_t)((e->reserved & ~(CASE_LOWER_BASE | CASE_LOWER_EXT)) | cf);
    return dir_put(drive_id, dir_cluster, lfn ? t : NULL, e, lba, idx);
}

static void stamp_new(dir_entry_t *e, uint8_t attr, uint16_t cluster) {
    memset(e, 0, sizeof(*e));
    e->attr = attr;
    e->cluster_lo = cluster;
    e->create_time = now_fat_time();
    e->create_date = now_fat_date();
    e->modify_time = e->create_time;
    e->modify_date = e->create_date;
}

/* mark the 8.3 entry at lba/idx free */
static bool free_slot(uint8_t drive_id, uint32_t lba, int idx) {
    uint8_t buf[512];
    if (!fs_read_sector(drive_id, lba, buf))
        return false;
    ((dir_entry_t *)buf)[idx].name[0] = DIR_ENTRY_FREE;
    return fs_write_sector(drive_id, lba, buf);
}

typedef struct {
    dir_cb cb;
    void *user;
} skipdot_ctx;

static bool skipdot_cb(uint8_t drive_id, dir_entry_t *e, const char *lname,
                       uint32_t lba, int idx, void *user) {
    skipdot_ctx *c = user;
    if (e->name[0] == '.')
        return true;
    return c->cb(drive_id, e, lname, lba, idx, c->user);
}

typedef struct {
    dir_entry_t *buf;
    char (*names)[FS_NAME_SZ];
    int max;
    int count;
} list_ctx;

static bool list_cb(uint8_t drive_id, dir_entry_t *e, const char *lname,
                    uint32_t lba, int idx, void *user) {
    (void)drive_id;
    (void)lba;
    (void)idx;
    list_ctx *ctx = user;
    if (ctx->count < ctx->max) {
        if (ctx->buf)
            ctx->buf[ctx->count] = *e;
        if (ctx->names) {
            if (lname)
                strcpy(ctx->names[ctx->count], lname);
            else
                fs_entry_name(e, ctx->names[ctx->count]);
        }
        ctx->count++;
    }
    return true;
}

/* exact 8.3 match, with where the entry sits */
typedef struct {
    const char *name83;
    dir_entry_t *out;
    uint32_t lba;
    int idx;
    bool found;
} find_ctx;

static bool find_cb(uint8_t drive_id, dir_entry_t *e, const char *lname,
                    uint32_t lba, int idx, void *user) {
    (void)drive_id;
    (void)lname;
    find_ctx *ctx = user;
    if (name83_eq(e->name, ctx->name83)) {
        if (ctx->out)
            *ctx->out = *e;
        ctx->lba = lba;
        ctx->idx = idx;
        ctx->found = true;
        return false;
    }
    return true;
}

static bool find83(uint8_t drive_id, uint16_t dir_cluster, const char *name83,
                   dir_entry_t *out, uint32_t *lba, int *idx) {
    find_ctx ctx = {name83, out, 0, 0, false};
    dir_iterate(drive_id, dir_cluster, find_cb, &ctx);
    if (ctx.found) {
        if (lba)
            *lba = ctx.lba;
        if (idx)
            *idx = ctx.idx;
    }
    return ctx.found;
}

typedef struct {
    const char *name;
    bool done;
    int action; /* 0: delete a file, 2: a folder */
} modify_ctx;

static bool modify_cb(uint8_t drive_id, dir_entry_t *e, const char *lname,
                      uint32_t lba, int idx, void *user) {
    (void)lname;
    modify_ctx *ctx = user;
    if (name83_eq(e->name, ctx->name)) {
        uint8_t sector_buf[512];
        if (!fs_read_sector(drive_id, lba, sector_buf))
            return false;
        dir_entry_t *entries = (dir_entry_t *)sector_buf;
        fat_free_chain(drive_id, entries[idx].cluster_lo);
        entries[idx].name[0] = DIR_ENTRY_FREE;
        fs_write_sector(drive_id, lba, sector_buf);
        ctx->done = true;
        return false;
    }
    return true;
}

static void extract_volume_label(fat_vol_t *v) {
    int j = 0;
    for (int i = 0; i < 11; i++) {
        char c = (char)v->bpb.volume_label[i];
        if (c == ' ' || c == '\0')
            break;
        v->label[j++] = c;
    }
    v->label[j] = '\0';

    if (j == 0) {
        uint8_t buf[512];
        if (fs_read_sector(v->drive_id, v->root_lba, buf)) {
            dir_entry_t *entries = (dir_entry_t *)buf;
            for (int i = 0; i < 16; i++) {
                if (entries[i].name[0] == DIR_ENTRY_END)
                    break;
                if ((entries[i].attr & ATTR_VOLUME_ID) &&
                    (entries[i].attr & 0x3F) != 0x0F) {
                    int k = 0;
                    for (int m = 0; m < 8 && entries[i].name[m] != ' '; m++)
                        v->label[k++] = entries[i].name[m];
                    for (int m = 0; m < 3 && entries[i].ext[m] != ' '; m++)
                        v->label[k++] = entries[i].ext[m];
                    v->label[k] = '\0';
                    break;
                }
            }
        }
    }

    if (v->label[0] == '\0' && v->drive_id < DRIVE_COUNT)
        strncpy(v->label, g_drive_paths[v->drive_id] + 1, 11);
}

/* any change to names on any disk */
uint32_t g_fs_rev;

static uint32_t s_boot_volume;

void fs_set_boot_volume(uint32_t lba) { s_boot_volume = lba; }

bool fs_bpb_valid(const uint8_t *b) {
    const bpb_t *p = (const bpb_t *)b;
    uint8_t spc = p->sectors_per_cluster;
    uint32_t total =
        p->total_sectors_16 ? p->total_sectors_16 : p->total_sectors_32;
    return b[510] == 0x55 && b[511] == 0xAA && (b[0] == 0xEB || b[0] == 0xE9) &&
           p->bytes_per_sector == 512 && spc && !(spc & (spc - 1)) &&
           p->reserved_sectors >= 1 &&
           (p->fat_count == 1 || p->fat_count == 2) && p->root_entry_count &&
           p->sectors_per_fat && total > 64;
}

bool fs_part_is_fat(uint8_t t) {
    return t == PART_TYPE_FAT12 || t == PART_TYPE_FAT16_SMALL ||
           t == PART_TYPE_FAT16 || t == PART_TYPE_FAT16_LBA;
}

bool fs_pick_partition(const uint8_t *mbr, uint32_t prefer_lba, uint32_t *lba,
                       uint32_t *sectors) {
    if (mbr[510] != 0x55 || mbr[511] != 0xAA)
        return false;
    int pick = -1;
    for (int pass = 0; pass < 3 && pick < 0; pass++)
        for (int i = 0; i < 4; i++) {
            const uint8_t *e = mbr + 0x1BE + i * 16;
            uint32_t st = (uint32_t)e[8] | (uint32_t)e[9] << 8 |
                          (uint32_t)e[10] << 16 | (uint32_t)e[11] << 24;
            if (!fs_part_is_fat(e[4]) || !st || (e[0] & 0x7F))
                continue;
            if ((pass == 0 && prefer_lba && st == prefer_lba) ||
                (pass == 1 && e[0] == 0x80) || pass == 2) {
                pick = i;
                break;
            }
        }
    if (pick < 0)
        return false;
    const uint8_t *e = mbr + 0x1BE + pick * 16;
    *lba = (uint32_t)e[8] | (uint32_t)e[9] << 8 | (uint32_t)e[10] << 16 |
           (uint32_t)e[11] << 24;
    *sectors = (uint32_t)e[12] | (uint32_t)e[13] << 8 | (uint32_t)e[14] << 16 |
               (uint32_t)e[15] << 24;
    return true;
}

uint8_t g_mount_gen[DRIVE_COUNT];

bool fs_mount_drive(uint8_t drive_id) {
    g_fs_rev++;
    if (drive_id >= DRIVE_COUNT)
        return false;
    g_mount_gen[drive_id]++;
    fat_vol_t *v = vol(drive_id);
    v->drive_id = drive_id;
    v->mounted = false;
    fs_usage_invalidate(drive_id);

    if (drive_id == DRIVE_CD0) /* ISO 9660 */
        return cd_check() == CD_READY && iso_mount(v);
    if (drive_id == DRIVE_NET0) /* FTP: when connected */
        return netfs_mount(v);

    uint8_t tmp_buf[512];
    v->base_lba = 0;
    fat_cache_drop(drive_id);
    if (fs_is_hd(drive_id)) {
        if (!fs_hd_where(drive_id, NULL, NULL, NULL) && !s_rescanning) {
            fs_rescan_volumes();
            return g_drives[drive_id].mounted;
        }
        if (!fs_hd_where(drive_id, &v->unit, &v->base_lba, NULL) ||
            v->unit == s_lock_dst)
            return false;
        if (!fs_read_sector(drive_id, 0, tmp_buf) || !fs_bpb_valid(tmp_buf)) {
            v->base_lba = 0;
            return false;
        }
    } else if (!fs_read_sector(drive_id, 0, tmp_buf))
        return false;
    memcpy(&v->bpb, tmp_buf, sizeof(bpb_t));
    if (v->bpb.bytes_per_sector != 512 || !v->bpb.sectors_per_cluster ||
        !v->bpb.fat_count) {

        if (drive_id != DRIVE_FDD0 && drive_id != DRIVE_FDD1)
            return false;
        uint8_t unit = drive_id == DRIVE_FDD0 ? 0 : 1;
        int m = fdd_media(unit);
        if (fs_read_sector(drive_id, 1, tmp_buf) &&
            fdd_media_from_byte(tmp_buf[0]))
            m = fdd_media_from_byte(tmp_buf[0]);
        if (m <= FDD_MEDIA_NONE || m > FDD_MEDIA_360K)
            return false;
        const fdd_format_t *f = &FDD_FORMATS[m];
        memset(&v->bpb, 0, sizeof(v->bpb));
        v->bpb.bytes_per_sector = 512;
        v->bpb.sectors_per_cluster = f->sec_per_clus;
        v->bpb.reserved_sectors = 1;
        v->bpb.fat_count = 2;
        v->bpb.root_entry_count = f->root_entries;
        v->bpb.total_sectors_16 = (uint16_t)(f->spt * f->heads * f->tracks);
        v->bpb.media_type = f->media_byte;
        v->bpb.sectors_per_fat = f->fat_sectors;
        v->bpb.sectors_per_track = f->spt;
        v->bpb.head_count = f->heads;
    }

    v->fat_lba = v->bpb.reserved_sectors;
    v->root_lba = v->fat_lba + v->bpb.fat_count * v->bpb.sectors_per_fat;
    uint32_t root_sectors = (v->bpb.root_entry_count * 32 + 511) / 512;
    v->data_lba = v->root_lba + root_sectors;

    uint32_t total = v->bpb.total_sectors_16 ? v->bpb.total_sectors_16
                                             : v->bpb.total_sectors_32;
    v->cluster_count = (total - v->data_lba) / v->bpb.sectors_per_cluster;
    v->fat_type = (v->cluster_count < 4085) ? FAT_TYPE_FAT12 : FAT_TYPE_FAT16;

    uint32_t fat_entries =
        (v->fat_type == FAT_TYPE_FAT12)
            ? (uint32_t)v->bpb.sectors_per_fat * 512u * 2u / 3u
            : (uint32_t)v->bpb.sectors_per_fat * 256u;
    if (fat_entries >= 2 && v->cluster_count > fat_entries - 2)
        v->cluster_count = fat_entries - 2;
    v->mounted = true;

    extract_volume_label(v);
    return true;
}

bool fs_select_drive(uint8_t drive_id) {
    if (drive_id >= DRIVE_COUNT || !g_drives[drive_id].mounted)
        return false;
    s_current_drive = drive_id;
    return true;
}

uint8_t fs_current_drive(void) { return s_current_drive; }

const char *fs_drive_label(uint8_t drive_id) {
    if (drive_id >= DRIVE_COUNT || !g_drives[drive_id].mounted)
        return "";
    return g_drives[drive_id].label;
}

bool fs_drive_mounted(uint8_t drive_id) {
    if (drive_id >= DRIVE_COUNT)
        return false;
    return g_drives[drive_id].mounted;
}

bool fs_part_is_extended(uint8_t t) {
    return t == 0x05 || t == 0x0F || t == 0x85;
}

const char *fs_part_type_name(uint8_t t) {
    switch (t) {
    case PART_WHOLE:
        return "FAT (no partitions)";
    case PART_TYPE_FAT12:
        return "FAT12";
    case PART_TYPE_FAT16_SMALL:
    case PART_TYPE_FAT16:
    case PART_TYPE_FAT16_LBA:
        return "FAT16";
    case 0x05:
    case 0x0F:
    case 0x85:
        return "Extended";
    case 0x07:
        return "NTFS/HPFS";
    case 0x0B:
    case 0x0C:
        return "FAT32";
    case 0x82:
        return "Linux swap";
    case 0x83:
        return "Linux";
    case 0xA5:
        return "BSD";
    default:
        return "Other";
    }
}

static uint32_t le32(const uint8_t *p) {
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 |
           (uint32_t)p[3] << 24;
}

int fs_list_partitions(uint8_t unit, fs_part_t *out, int max) {
    if (max <= 0)
        return 0;
    static uint8_t b[512];
    const ata_disk_t *a = ata_unit(unit);
    if (!a || !a->present || !ata_read_sector(unit, 0, b))
        return -1;
    int n = 0;
    if (fs_bpb_valid(b)) {
        const bpb_t *p = (const bpb_t *)b;
        memset(&out[0], 0, sizeof(out[0]));
        out[0].type = PART_WHOLE;
        out[0].sectors =
            p->total_sectors_16 ? p->total_sectors_16 : p->total_sectors_32;
        out[0].slot = -1;
        out[0].drive = fs_hd_find(unit, 0);
        return 1;
    }
    if (b[510] != 0x55 || b[511] != 0xAA)
        return 0;
    uint32_t ext = 0;
    uint8_t mbr[64];
    memcpy(mbr, b + 0x1BE, 64);
    for (int i = 0; i < 4; i++) {
        const uint8_t *e = mbr + i * 16;
        uint32_t st = le32(e + 8), len = le32(e + 12);
        if (!e[4] || !len)
            continue;
        if (fs_part_is_extended(e[4])) {
            if (!ext)
                ext = st;
            continue;
        }
        if (n < max) {
            memset(&out[n], 0, sizeof(out[n]));
            out[n].type = e[4];
            out[n].lba = st;
            out[n].sectors = len;
            out[n].active = e[0] == 0x80;
            out[n].slot = (int8_t)i;
            out[n].drive = DRIVE_COUNT;
            out[n].entry = (uint8_t)i;
            n++;
        }
    }

    uint32_t ebr = ext;
    for (int k = 0; ebr && k < 32 && n < max; k++) {
        if (!ata_read_sector(unit, ebr, b) || b[510] != 0x55 || b[511] != 0xAA)
            break;
        const uint8_t *e = b + 0x1BE, *next = b + 0x1CE;
        if (e[4] && le32(e + 12)) {
            memset(&out[n], 0, sizeof(out[n]));
            out[n].type = e[4];
            out[n].lba = ebr + le32(e + 8);
            out[n].sectors = le32(e + 12);
            out[n].logical = true;
            out[n].slot = (int8_t)(4 + k);
            out[n].drive = DRIVE_COUNT;
            out[n].table = ebr;
            n++;
        }
        uint32_t nx = fs_part_is_extended(next[4]) ? le32(next + 8) : 0;
        ebr = nx ? ext + nx : 0;
    }
    for (int i = 0; i < n; i++)
        out[i].drive = fs_hd_find(unit, out[i].lba);
    return n;
}

/* a FAT volume that mounts */
static bool fat_at(uint8_t unit, uint32_t lba) {
    static uint8_t b[512];
    return ata_read_sector(unit, lba, b) && fs_bpb_valid(b);
}

/* HDA..HDH: the volume ASMOS started from first, then that disk's others, then
 * the other disks' */
static void scan_volumes(void) {
    memset(s_hd, 0, sizeof(s_hd));
    int n = 0;
    for (int u = 0; u < ata_unit_count() && n < HD_VOLUMES; u++) {
        fs_part_t p[16];
        int np = fs_list_partitions((uint8_t)u, p, 16);
        int first = -1;
        if (u == 0) {
            for (int pass = 0; pass < 3 && first < 0; pass++)
                for (int i = 0; i < np; i++) {
                    bool fat =
                        p[i].type == PART_WHOLE || fs_part_is_fat(p[i].type);
                    if (!fat || p[i].logical)
                        continue;
                    if ((pass == 0 && s_boot_volume &&
                         p[i].lba == s_boot_volume) ||
                        (pass == 1 && p[i].active) || pass == 2) {
                        first = i;
                        break;
                    }
                }
        }
        for (int k = -1; k < np && n < HD_VOLUMES; k++) {
            int i = k < 0 ? first : k;
            if (i < 0 || (k >= 0 && i == first))
                continue;
            if (p[i].type != PART_WHOLE && !fs_part_is_fat(p[i].type))
                continue;
            if (!fat_at((uint8_t)u, p[i].lba))
                continue;
            s_hd[n].used = true;
            s_hd[n].unit = (uint8_t)u;
            s_hd[n].lba = p[i].lba;
            s_hd[n].sectors = p[i].sectors;
            n++;
        }
    }
}

void fs_unmount_unit(uint8_t unit) {
    for (int i = 0; i < HD_VOLUMES; i++)
        if (s_hd[i].used && s_hd[i].unit == unit)
            fs_unmount(HD_IDS[i]);
}

uint8_t fs_hd_find(uint8_t unit, uint32_t lba) {
    for (int i = 0; i < HD_VOLUMES; i++)
        if (s_hd[i].used && s_hd[i].unit == unit && s_hd[i].lba == lba)
            return HD_IDS[i];
    return DRIVE_COUNT;
}

void fs_rescan_volumes(void) {
    s_rescanning = true;
    for (int i = 0; i < HD_VOLUMES; i++)
        fs_unmount(HD_IDS[i]);
    scan_volumes();
    for (int i = 0; i < HD_VOLUMES; i++)
        if (s_hd[i].used)
            fs_mount_drive(HD_IDS[i]);
    s_rescanning = false;
    g_fs_rev++;
}

bool fs_mount(void) {
    memset(g_drives, 0, sizeof(g_drives));
    scan_volumes();
    bool hda = fs_mount_drive(DRIVE_HDA);
    for (int i = 1; i < HD_VOLUMES; i++)
        if (s_hd[i].used)
            fs_mount_drive(HD_IDS[i]);
    if (fdd_init(0))
        fs_mount_drive(DRIVE_FDD0);
    if (fdd_init(1))
        fs_mount_drive(DRIVE_FDD1);
    if (cd_present() && cd_check() == CD_CHANGED)
        cd_check();
    fs_mount_drive(DRIVE_CD0);
    s_current_drive = DRIVE_HDA;
    dir_context.drive_id = DRIVE_HDA;
    dir_context.current_cluster = 0;
    strcpy(dir_context.path, "/");
    return hda;
}

void fs_unmount(uint8_t drive_id) {
    g_fs_rev++;
    if (drive_id >= DRIVE_COUNT)
        return;
    g_mount_gen[drive_id]++;
    g_drives[drive_id].mounted = false;
    fs_usage_invalidate(drive_id);
    fat_cache_drop(drive_id);
    if (drive_id == DRIVE_CD0)
        iso_unmount();
}

/* A disc in, out or swapped */
bool fs_cd_poll(void) {
    static uint32_t last;
    if (!cd_present() || pit_ticks - last < 500)
        return false;
    last = pit_ticks;
    cd_state_t st = cd_check();
    bool was = g_drives[DRIVE_CD0].mounted;
    if (st == CD_CHANGED || st == CD_EMPTY) {
        if (was)
            fs_unmount(DRIVE_CD0);
        if (st == CD_CHANGED && cd_check() == CD_READY)
            fs_mount_drive(DRIVE_CD0);
    } else if (st == CD_READY && !was) {
        fs_mount_drive(DRIVE_CD0);
    }
    return was != g_drives[DRIVE_CD0].mounted || (st == CD_CHANGED && was);
}

/* A disk taken out raises the change line; reading it doesn't move the head,
 * so unmounting is silent. Insertion is seen when the drive is opened
 * (fdd_insert): checking an empty drive would step the head (a click). */
bool fs_fdd_poll(uint8_t *lost) {
    static uint32_t last;
    *lost = DRIVE_COUNT;
    if (pit_ticks - last < 500)
        return false;
    last = pit_ticks;
    bool gone = false;
    for (uint8_t id = DRIVE_FDD0; id <= DRIVE_FDD1; id++) {
        bool l;
        if (!g_drives[id].mounted ||
            !fdd_door_opened(id == DRIVE_FDD0 ? 0 : 1, &l))
            continue;
        fs_unmount(id);
        s_remount[id] = false;
        gone = true;
        if (l)
            *lost = id;
    }
    return gone;
}

static const char *next_component(const char *p, char out[FS_NAME_SZ + 2]) {
    int i = 0;
    while (*p && *p != '/') {
        if (i < FS_NAME_SZ + 1)
            out[i++] = *p;
        p++;
    }
    out[i] = '\0';
    return p;
}

// profiles
static char s_profile[40];

void fs_set_profile(const char *dir) {
    strlcpy(s_profile, dir ? dir : "", sizeof(s_profile));
}
const char *fs_profile(void) { return s_profile; }

/* "/DESKTOP...", "/PREFS...", "/DOWNLOADS..." (or "/HDA/...") */
static const char *profile_map(const char *path, char *buf, int sz) {
    static const char *const ALIAS[3] = {"DESKTOP", "PREFS", "DOWNLOADS"};
    if (!s_profile[0] || !path || path[0] != '/')
        return path;
    const char *p = path + 1;
    if (!strncasecmp(p, "HDA", 3) && (p[3] == '/' || !p[3]))
        p += p[3] ? 4 : 3;
    for (int i = 0; i < 3; i++) {
        int n = (int)strlen(ALIAS[i]);
        if (!strncasecmp(p, ALIAS[i], (size_t)n) && (p[n] == '/' || !p[n])) {
            snprintf(buf, (size_t)sz, "%s/%s%s", s_profile, ALIAS[i], p + n);
            return buf;
        }
    }
    return path;
}

bool fs_resolve_dir(const char *path, uint8_t *out_drive,
                    uint16_t *out_cluster) {
    uint8_t drive;
    uint16_t cluster = 0;
    if (!path || !*path)
        return false;
    char mapped[FS_PATH_SZ + 40];
    path = profile_map(path, mapped, sizeof(mapped));
    if (*path == '/') {
        drive = DRIVE_HDA;
        path++;
        if (!*path) {
            *out_drive = DRIVE_HDA;
            *out_cluster = 0;
            return true;
        }
    } else {
        drive = dir_context.drive_id;
        cluster = dir_context.current_cluster;
    }

    char component[FS_NAME_SZ + 2];
    while (*path) {
        while (*path == '/')
            path++;
        if (!*path)
            break;
        path = next_component(path, component);

        if (cluster == 0 && drive == DRIVE_HDA && strcmp(component, "HDA") == 0)
            continue;
        bool crossed = false;
        for (int m = 0; m < VFS_MOUNT_COUNT; m++) {
            const char *mp = g_vfs_mounts[m].path + 1;
            if (strcasecmp(component, mp) == 0) {
                uint8_t target = g_vfs_mounts[m].drive_id;
                if (!drive_ready(target))
                    return false;
                drive = target;
                cluster = 0;
                crossed = true;
                break;
            }
        }
        if (crossed)
            continue;

        dir_entry_t de;
        if (!lookup(drive, cluster, component, &de, NULL, NULL, NULL))
            return false;
        if (!(de.attr & ATTR_DIRECTORY))
            return false;
        cluster = de.cluster_lo;
    }
    *out_drive = drive;
    *out_cluster = cluster;
    return true;
}

bool fs_get_usage(uint32_t *total_bytes, uint32_t *used_bytes) {
    uint8_t d = dir_context.drive_id;
    fat_vol_t *v = vol(d);
    if (!v->mounted)
        return false;
    *total_bytes = (v->bpb.total_sectors_32 ? v->bpb.total_sectors_32
                                            : v->bpb.total_sectors_16) *
                   v->bpb.bytes_per_sector;
    uint32_t used = 0;
    for (uint16_t c = 2; c < (uint16_t)(v->cluster_count + 2); c++) {
        uint16_t val = fat_get(d, c);
        if (val != FAT16_FREE && val != FAT16_BAD)
            used++;
    }
    *used_bytes = used * v->bpb.bytes_per_sector * v->bpb.sectors_per_cluster;
    return true;
}

/* Used-cluster counts. Counting walks the whole FAT, so the result is
 * cached until the FAT changes (fat_set) or the drive is (un)mounted. */
static bool s_usage_valid[DRIVE_COUNT];
static uint32_t s_usage_used[DRIVE_COUNT];

void fs_usage_invalidate(uint8_t drive_id) {
    if (drive_id < DRIVE_COUNT)
        s_usage_valid[drive_id] = false;
}

/* One read per FAT sector */
static bool count_used_clusters(fat_vol_t *v, uint8_t d, uint32_t *out) {
    uint8_t buf[1024];
    uint32_t loaded = 0xFFFFFFFFu, used = 0;
    uint32_t fat_secs = v->bpb.sectors_per_fat;
    for (uint32_t c = 2; c < v->cluster_count + 2; c++) {
        bool fat12 = v->fat_type == FAT_TYPE_FAT12;
        uint32_t off = fat12 ? c * 3 / 2 : c * 2;
        uint32_t sec = off / 512;
        if (sec != loaded) {
            if (!fs_read_sector(d, v->fat_lba + sec, buf))
                return false;
            if (sec + 1 < fat_secs &&
                !fs_read_sector(d, v->fat_lba + sec + 1, buf + 512))
                return false;
            loaded = sec;
        }
        uint32_t o = off % 512;
        uint16_t val = buf[o] | ((uint16_t)buf[o + 1] << 8);
        if (fat12) {
            val = (c & 1) ? (val >> 4) : (val & 0x0FFF);
            if (val != 0 && val != FAT12_BAD)
                used++;
        } else if (val != FAT16_FREE && val != FAT16_BAD) {
            used++;
        }
    }
    *out = used;
    return true;
}

bool fs_get_usage_drive(uint8_t drive_id, uint32_t *total_bytes,
                        uint32_t *used_bytes) {
    if (drive_id >= DRIVE_COUNT || !g_drives[drive_id].mounted)
        return false;
    if (drive_id == DRIVE_CD0) { /* CD is full */
        *total_bytes = *used_bytes = iso_size_bytes();
        return true;
    }
    if (drive_id == DRIVE_NET0)
        return false;
    fat_vol_t *v = &g_drives[drive_id];
    *total_bytes = (v->bpb.total_sectors_32 ? v->bpb.total_sectors_32
                                            : v->bpb.total_sectors_16) *
                   v->bpb.bytes_per_sector;
    if (!s_usage_valid[drive_id]) {
        if (!count_used_clusters(v, drive_id, &s_usage_used[drive_id]))
            return false;
        s_usage_valid[drive_id] = true;
    }
    *used_bytes = s_usage_used[drive_id] * v->bpb.bytes_per_sector *
                  v->bpb.sectors_per_cluster;
    return true;
}
void fs_make_83(const char *filename, char *out83) {
    memset(out83, ' ', 11);
    out83[11] = '\0';
    int i = 0, j = 0;
    while (filename[i] == ' ')
        i++;
    if (filename[i] == '.') {
        out83[0] = '.';
        if (filename[i + 1] == '.') {
            out83[1] = '.';
            return;
        }
        if (filename[i + 1] == '\0' || filename[i + 1] == ' ')
            return;
        i++;
    }
    while (filename[i] && filename[i] != '.' && j < 8) {
        char c = filename[i++];
        if (c == '"' || c == '*' || c == '/' || c == ':' || c == '<' ||
            c == '>' || c == '?' || c == '\\' || c == '|')
            continue;
        out83[j++] = (c >= 'a' && c <= 'z') ? c - 32 : c;
    }
    if (filename[i] == '.')
        i++;
    j = 8;
    while (filename[i] && j < 11) {
        char c = filename[i++];
        if (c == '"' || c == '*' || c == '/' || c == ':' || c == '<' ||
            c == '>' || c == '?' || c == '\\' || c == '|')
            continue;
        out83[j++] = (c >= 'a' && c <= 'z') ? c - 32 : c;
    }
}

static bool resolve_ex(const char *path, uint8_t *out_drive,
                       uint16_t *out_parent_cluster, char out_name83[12],
                       char leaf[FS_NAME_SZ], bool *exists) {
    if (!path || !*path)
        return false;
    char mapped[FS_PATH_SZ + 40];
    path = profile_map(path, mapped, sizeof(mapped));

    uint8_t cur_drive = dir_context.drive_id;
    uint16_t cur_cluster = dir_context.current_cluster;
    const char *ptr = path;

    if (*ptr == '/') {
        cur_drive = DRIVE_HDA;
        cur_cluster = 0;
        ptr++;
        if (!*ptr) {
            *out_drive = DRIVE_HDA;
            *out_parent_cluster = 0;
            memset(out_name83, ' ', 11);
            out_name83[11] = '\0';
            leaf[0] = '\0';
            *exists = true;
            return true;
        }
    }

    char component[FS_NAME_SZ + 2];
    while (true) {
        ptr = next_component(ptr, component);
        while (*ptr == '/')
            ptr++;

        bool is_leaf = (*ptr == '\0');
        if (is_leaf) {
            if (!name_trim(component, leaf))
                return false;
            *out_drive = cur_drive;
            *out_parent_cluster = cur_cluster;
            dir_entry_t e;
            if (lookup(cur_drive, cur_cluster, leaf, &e, NULL, NULL, NULL)) {
                memcpy(out_name83, e.name, 11);
                out_name83[11] = '\0';
                *exists = true;
                return true;
            }
            *exists = false;
            uint8_t cf;
            if (!needs_lfn(leaf, &cf)) {
                fs_make_83(leaf, out_name83);
                return true;
            }
            return make_alias(cur_drive, cur_cluster, leaf, out_name83);
        }

        if (cur_drive == DRIVE_HDA && cur_cluster == 0) {
            if (strcmp(component, "HDA") == 0)
                continue;

            bool crossed = false;
            for (int m = 0; m < VFS_MOUNT_COUNT; m++) {
                const char *mp_name = g_vfs_mounts[m].path + 1;
                if (strcasecmp(component, mp_name) == 0) {
                    uint8_t target = g_vfs_mounts[m].drive_id;
                    if (!drive_ready(target))
                        return false;
                    cur_drive = target;
                    cur_cluster = 0;
                    crossed = true;
                    break;
                }
            }
            if (crossed)
                continue;
        }

        dir_entry_t entry;
        if (!lookup(cur_drive, cur_cluster, component, &entry, NULL, NULL,
                    NULL))
            return false;
        if (!(entry.attr & ATTR_DIRECTORY))
            return false;
        cur_cluster = entry.cluster_lo;
    }
}

bool fs_resolve(const char *path, uint8_t *out_drive,
                uint16_t *out_parent_cluster, char out_name83[12]) {
    char leaf[FS_NAME_SZ];
    bool ex;
    return resolve_ex(path, out_drive, out_parent_cluster, out_name83, leaf,
                      &ex);
}

bool fs_chdir(const char *path) {
    if (!path || !*path)
        return false;
    if (strcmp(path, "/") == 0) {
        dir_context.drive_id = DRIVE_HDA;
        dir_context.current_cluster = 0;
        strcpy(dir_context.path, "/");
        return true;
    }

    uint8_t target_drive;
    uint16_t target_parent;
    char target_name83[12];
    if (!fs_resolve(path, &target_drive, &target_parent, target_name83))
        return false;

    dir_entry_t entry;
    if (!fs_find_in_dir(target_drive, target_parent, target_name83, &entry))
        return false;
    if (!(entry.attr & ATTR_DIRECTORY))
        return false;

    char new_path[FS_PATH_SZ];
    if (path[0] == '/') {
        strncpy(new_path, path, FS_PATH_MAX);
    } else {
        strncpy(new_path, dir_context.path, FS_PATH_MAX);
        new_path[FS_PATH_MAX] = '\0';
        if (strcmp(new_path, "/") != 0)
            strncat(new_path, "/", FS_PATH_MAX - strlen(new_path));
        strncat(new_path, path, FS_PATH_MAX - strlen(new_path));
    }
    new_path[FS_PATH_MAX] = '\0';

    char *comps[64];
    int comp_len[64];
    int top = 0;
    char *p = new_path;
    while (*p) {
        while (*p == '/')
            p++;
        if (!*p)
            break;
        char *start = p;
        int len = 0;
        while (*p && *p != '/') {
            p++;
            len++;
        }
        if (len == 1 && start[0] == '.')
            continue;
        else if (len == 2 && start[0] == '.' && start[1] == '.') {
            if (top > 0)
                top--;
        } else if (top < 64) {
            comps[top] = start;
            comp_len[top] = len;
            top++;
        }
    }

    dir_context.drive_id = target_drive;
    dir_context.current_cluster = entry.cluster_lo;
    if (top == 0) {
        strcpy(dir_context.path, "/");
    } else {
        int out_idx = 0;
        for (int i = 0; i < top; i++) {
            if (out_idx + 1 + comp_len[i] > FS_PATH_MAX)
                break;
            dir_context.path[out_idx++] = '/';
            for (int j = 0; j < comp_len[i]; j++)
                dir_context.path[out_idx++] = comps[i][j];
        }
        dir_context.path[out_idx] = '\0';
    }
    return true;
}

bool fs_pwd(char *buf, int buflen) {
    if (!buf || buflen < 2)
        return false;
    strncpy(buf, dir_context.path, buflen - 1);
    buf[buflen - 1] = '\0';
    return true;
}

bool fs_find_in_dir(uint8_t drive_id, uint16_t dir_cluster, const char *name83,
                    dir_entry_t *out) {
    dir_entry_t tmp;
    return find83(drive_id, dir_cluster, name83, out ? out : &tmp, NULL, NULL);
}

bool fs_find(const char *path, dir_entry_t *out) {
    uint8_t drive_id;
    uint16_t dir_cluster;
    char name83[12], leaf[FS_NAME_SZ];
    bool ex;
    if (!resolve_ex(path, &drive_id, &dir_cluster, name83, leaf, &ex) || !ex)
        return false;
    return fs_find_in_dir(drive_id, dir_cluster, name83, out);
}

bool fs_name_of(const char *path, char out[FS_NAME_SZ]) {
    uint8_t drive_id;
    uint16_t dir_cluster;
    char name83[12], leaf[FS_NAME_SZ];
    bool ex;
    if (!resolve_ex(path, &drive_id, &dir_cluster, name83, leaf, &ex) || !ex)
        return false;
    if (!leaf[0]) {
        strcpy(out, "/");
        return true;
    }
    return lookup(drive_id, dir_cluster, leaf, NULL, out, NULL, NULL);
}

bool fs_list_dir(uint8_t drive_id, uint16_t dir_cluster, dir_entry_t *buf,
                 int max, int *count) {
    list_ctx ctx = {buf, NULL, max, 0};
    bool ok = dir_iterate(drive_id, dir_cluster, list_cb, &ctx);
    *count = ctx.count;
    return ok;
}

typedef struct {
    fs_walk_cb cb;
    void *user;
} walk_ctx;

static bool walk_cb(uint8_t drive_id, dir_entry_t *e, const char *lname,
                    uint32_t lba, int idx, void *user) {
    (void)drive_id;
    (void)lba;
    (void)idx;
    walk_ctx *w = user;
    if (e->name[0] == '.')
        return true;
    char nm[FS_NAME_SZ];
    if (lname)
        strcpy(nm, lname);
    else
        fs_entry_name(e, nm);
    return w->cb(e, nm, w->user);
}

bool fs_walk_dir(uint8_t drive_id, uint16_t dir_cluster, fs_walk_cb cb,
                 void *user) {
    walk_ctx w = {cb, user};
    return cb && dir_iterate(drive_id, dir_cluster, walk_cb, &w);
}

bool fs_list_dir_names(uint8_t drive_id, uint16_t dir_cluster, dir_entry_t *buf,
                       char (*names)[FS_NAME_SZ], int max, int *count) {
    list_ctx ctx = {buf, names, max, 0};
    bool ok = dir_iterate(drive_id, dir_cluster, list_cb, &ctx);
    *count = ctx.count;
    return ok;
}

static bool any_cb(uint8_t drive_id, dir_entry_t *e, const char *lname,
                   uint32_t lba, int idx, void *user) {
    (void)drive_id, (void)lname, (void)lba, (void)idx;
    if (e->name[0] == '.')
        return true;
    *(bool *)user = true;
    return false;
}

bool fs_is_dir_empty(uint8_t drive_id, uint16_t cluster) {
    if (cluster == 0)
        return false;
    if (drive_id == DRIVE_CD0 || drive_id == DRIVE_NET0) {
        bool any = false;
        dir_iterate(drive_id, cluster, any_cb, &any);
        return !any;
    }
    fat_vol_t *v = vol(drive_id);
    uint16_t cur = cluster;
    uint8_t sector_buf[512];
    int safety = 0;
    while (vol_cluster_active(v, cur) && safety++ < 65536) {
        uint32_t start_lba = fat_cluster_to_lba(drive_id, cur);
        for (uint32_t s = 0; s < v->bpb.sectors_per_cluster; s++) {
            if (!fs_read_sector(drive_id, start_lba + s, sector_buf))
                return false;
            dir_entry_t *entries = (dir_entry_t *)sector_buf;
            for (int i = 0; i < 16; i++) {
                uint8_t first = entries[i].name[0];
                if (first == DIR_ENTRY_END)
                    return true;
                if (first == DIR_ENTRY_FREE || first == '.')
                    continue;
                if ((entries[i].attr & 0x3F) == ATTR_LFN)
                    continue;
                return false;
            }
        }
        cur = fat_get(drive_id, cur);
    }
    return true;
}

void fs_wipe_cluster(uint8_t drive_id, uint16_t cluster) {
    fat_vol_t *v = vol(drive_id);
    if (!vol_cluster_active(v, cluster))
        return;
    uint16_t cur = cluster;
    int safety = 0;
    while (vol_cluster_active(v, cur) && safety++ < 65536) {
        uint32_t start_lba = fat_cluster_to_lba(drive_id, cur);
        for (uint32_t s = 0; s < v->bpb.sectors_per_cluster; s++) {
            uint8_t local_buf[512];
            if (!fs_read_sector(drive_id, start_lba + s, local_buf)) {
                fat_set(drive_id, cur, FAT16_BAD);
                return;
            }
            dir_entry_t *entries = (dir_entry_t *)local_buf;
            for (int i = 0; i < 16; i++) {
                uint8_t first = entries[i].name[0];
                if (first == DIR_ENTRY_END) {
                    fat_free_chain(drive_id, cluster);
                    return;
                }
                if (first == DIR_ENTRY_FREE || first == '.')
                    continue;
                if ((entries[i].attr & 0x3F) == ATTR_LFN)
                    continue;
                if (entries[i].attr & ATTR_DIRECTORY)
                    fs_wipe_cluster(drive_id, entries[i].cluster_lo);
                else
                    fat_free_chain(drive_id, entries[i].cluster_lo);
            }
        }
        cur = fat_get(drive_id, cur);
    }
    fat_free_chain(drive_id, cluster);
}

bool fs_open(const char *path, fat_file_t *f) {
    uint8_t drive_id;
    uint16_t dir_cluster;
    char name83[12], leaf[FS_NAME_SZ];
    bool ex;
    if (!resolve_ex(path, &drive_id, &dir_cluster, name83, leaf, &ex) || !ex)
        return false;
    if (drive_id == DRIVE_NET0)
        return netfs_open(f, dir_cluster, name83);
    dir_entry_t entry;
    uint32_t lba;
    int idx;
    if (!find83(drive_id, dir_cluster, name83, &entry, &lba, &idx))
        return false;
    memset(f, 0, sizeof(fat_file_t));
    f->entry = entry;
    f->cur_cluster = entry.cluster_lo;
    f->dir_cluster = dir_cluster;
    f->dir_entry_lba = lba;
    f->dir_entry_idx = idx;
    f->open = true;
    f->drive_id = drive_id;
    return true;
}

bool fs_create(const char *path, fat_file_t *f) {
    g_fs_rev++;
    uint8_t drive_id;
    uint16_t dir_cluster;
    char name83[12], leaf[FS_NAME_SZ];
    bool ex;
    if (!resolve_ex(path, &drive_id, &dir_cluster, name83, leaf, &ex) || ex ||
        drive_id == DRIVE_CD0)
        return false;
    if (drive_id == DRIVE_NET0)
        return netfs_create(f, dir_cluster, leaf);

    uint16_t cluster = fat_alloc(drive_id);
    if (cluster == 0)
        return false;
    dir_entry_t e;
    stamp_new(&e, ATTR_ARCHIVE, cluster);
    uint32_t lba;
    int idx;
    if (!make_entry(drive_id, dir_cluster, leaf, &e, &lba, &idx)) {
        fat_free_chain(drive_id, cluster);
        return false;
    }

    memset(f, 0, sizeof(fat_file_t));
    f->entry = e;
    f->dir_entry_lba = lba;
    f->dir_entry_idx = idx;
    f->cur_cluster = cluster;
    f->dir_cluster = dir_cluster;
    f->open = true;
    f->drive_id = drive_id;
    return true;
}

static void run_done(fat_file_t *f, uint32_t n, uint32_t first, fat_vol_t *v) {
    f->cur_offset += n * 512;
    f->cur_cluster = (uint16_t)(f->cur_cluster +
                                (first + n - 1) / v->bpb.sectors_per_cluster);
}

int fs_read(fat_file_t *f, void *buf, int len) {
    if (!f->open)
        return -1;
    if (f->drive_id == DRIVE_CD0)
        return iso_read(f, buf, len);
    if (f->drive_id == DRIVE_NET0)
        return netfs_read(f, buf, len);
    fat_vol_t *v = vol(f->drive_id);
    uint8_t *out = (uint8_t *)buf;
    int total = 0;
    uint32_t filesize = f->entry.file_size;
    uint32_t cluster_bytes = v->bpb.sectors_per_cluster * 512;

    while (len > 0 && f->cur_offset < filesize) {
        if (f->cur_offset > 0 && f->cur_offset % cluster_bytes == 0) {
            uint16_t next = fat_get(f->drive_id, f->cur_cluster);
            if (vol_is_eoc(v, next) || next == 0)
                break;
            f->cur_cluster = next;
        }

        if (!vol_cluster_active(v, f->cur_cluster))
            break;

        uint32_t offset_in_cluster = f->cur_offset % cluster_bytes;
        uint32_t sector_in_cluster = offset_in_cluster / 512;
        uint32_t offset_in_sector = offset_in_cluster % 512;
        uint32_t lba = fat_cluster_to_lba(f->drive_id, f->cur_cluster);
        if (lba == 0xFFFFFFFF)
            break;
        lba += sector_in_cluster;

        uint32_t whole = (uint32_t)len < filesize - f->cur_offset
                             ? (uint32_t)len / 512
                             : (filesize - f->cur_offset) / 512;
        if (offset_in_sector == 0 && whole >= 2) {
            int n = sector_run(f->drive_id, f->cur_cluster, sector_in_cluster,
                               whole);
            if (!fs_read_sectors(f->drive_id, lba, n, out))
                break;
            run_done(f, (uint32_t)n, sector_in_cluster, v);
            out += n * 512;
            total += n * 512;
            len -= n * 512;
            continue;
        }

        uint8_t local_buf[512];
        if (!fs_read_sector(f->drive_id, lba, local_buf))
            break;

        int can_read = 512 - (int)offset_in_sector;
        int remaining = (int)(filesize - f->cur_offset);
        if (can_read > remaining)
            can_read = remaining;
        if (can_read > len)
            can_read = len;

        memcpy(out, local_buf + offset_in_sector, can_read);
        out += can_read;
        total += can_read;
        len -= can_read;
        f->cur_offset += can_read;
    }
    return total;
}

static int done_write(fat_file_t *f, int total, fat_vol_t *v) {
    (void)v;
    if (total >= 0) {
        f->entry.modify_time = now_fat_time();
        f->entry.modify_date = now_fat_date();
    }
    return total;
}

static int write_fat_file(fat_file_t *f, const void *buf, int len);

int fs_write(fat_file_t *f, const void *buf, int len) {
    if (!f->open || f->drive_id == DRIVE_CD0)
        return -1;
    if (f->drive_id == DRIVE_NET0)
        return netfs_write(f, buf, len);
    fat_batch_begin(f->drive_id);
    int r = write_fat_file(f, buf, len);
    return fat_batch_end() ? r : -1;
}

static int write_fat_file(fat_file_t *f, const void *buf, int len) {
    fat_vol_t *v = vol(f->drive_id);
    const uint8_t *in = (const uint8_t *)buf;
    int total = 0;
    uint8_t write_sector_buf[512];
    uint32_t cluster_bytes = v->bpb.sectors_per_cluster * 512;

    while (len > 0) {
        if (f->cur_offset > 0 && f->cur_offset % cluster_bytes == 0) {
            uint16_t next = fat_get(f->drive_id, f->cur_cluster);
            if (vol_is_eoc(v, next) || next == 0) {
                uint16_t new_cluster = fat_alloc(f->drive_id);
                if (new_cluster == 0) {
                    return done_write(f, -1, v);
                }
                fat_set(f->drive_id, f->cur_cluster, new_cluster);
                f->cur_cluster = new_cluster;
            } else {
                f->cur_cluster = next;
            }
        } else if (f->cur_offset == 0 &&
                   !vol_cluster_active(v, f->cur_cluster)) {
            uint16_t new_cluster = fat_alloc(f->drive_id);
            if (new_cluster == 0) {
                return done_write(f, -1, v);
            }
            f->entry.cluster_lo = new_cluster;
            f->cur_cluster = new_cluster;
        }

        if (!vol_cluster_active(v, f->cur_cluster))
            break;

        uint32_t offset_in_cluster = f->cur_offset % cluster_bytes;
        uint32_t sector_in_cluster = offset_in_cluster / 512;
        uint32_t offset_in_sector = offset_in_cluster % 512;
        uint32_t lba =
            fat_cluster_to_lba(f->drive_id, f->cur_cluster) + sector_in_cluster;

        if (offset_in_sector == 0 && len >= 1024) {
            int n = sector_run(f->drive_id, f->cur_cluster, sector_in_cluster,
                               (uint32_t)len / 512);
            if (!fs_write_sectors(f->drive_id, lba, n, in))
                return done_write(f, -1, v);
            run_done(f, (uint32_t)n, sector_in_cluster, v);
            in += n * 512;
            total += n * 512;
            len -= n * 512;
            if (f->cur_offset > f->entry.file_size)
                f->entry.file_size = f->cur_offset;
            continue;
        }

        if (offset_in_sector != 0 || len < 512) {
            if (!fs_read_sector(f->drive_id, lba, write_sector_buf))
                break;
        } else {
            memset(write_sector_buf, 0, 512);
        }

        int can_write = 512 - (int)offset_in_sector;
        if (can_write > len)
            can_write = len;

        memcpy(write_sector_buf + offset_in_sector, in, can_write);
        if (!fs_write_sector(f->drive_id, lba, write_sector_buf)) {
            return done_write(f, -1, v);
        }

        in += can_write;
        total += can_write;
        len -= can_write;
        f->cur_offset += can_write;
        if (f->cur_offset > f->entry.file_size)
            f->entry.file_size = f->cur_offset;
    }

    f->entry.modify_time = now_fat_time();
    f->entry.modify_date = now_fat_date();
    return total;
}

bool fs_seek(fat_file_t *f, uint32_t offset) {
    if (!f->open || offset > f->entry.file_size)
        return false;
    if (f->drive_id == DRIVE_NET0)
        return netfs_seek(f, offset);
    if (f->drive_id == DRIVE_CD0) {
        f->cur_offset = offset;
        return true;
    }
    fat_vol_t *v = vol(f->drive_id);
    f->cur_offset = offset;
    f->cur_cluster = f->entry.cluster_lo;
    uint32_t cluster_bytes = v->bpb.sectors_per_cluster * 512;

    uint32_t clusters_to_skip = offset ? (offset - 1) / cluster_bytes : 0;
    for (uint32_t i = 0; i < clusters_to_skip; i++) {
        if (!vol_cluster_active(v, f->cur_cluster))
            return false;
        f->cur_cluster = fat_get(f->drive_id, f->cur_cluster);
    }
    return true;
}

int fs_tell(fat_file_t *f) {
    if (!f || !f->open)
        return -1;
    return (int)f->cur_offset;
}

bool fs_close(fat_file_t *f) {
    if (!f->open)
        return false;
    if (f->drive_id == DRIVE_CD0) {
        f->open = false;
        return true;
    }
    if (f->drive_id == DRIVE_NET0)
        return netfs_close(f);
    uint8_t close_buf[512];
    if (!fs_read_sector(f->drive_id, f->dir_entry_lba, close_buf))
        return false;
    dir_entry_t *entries = (dir_entry_t *)close_buf;
    entries[f->dir_entry_idx].file_size = f->entry.file_size;
    entries[f->dir_entry_idx].cluster_lo = f->entry.cluster_lo;
    entries[f->dir_entry_idx].modify_time = f->entry.modify_time;
    entries[f->dir_entry_idx].modify_date = f->entry.modify_date;
    if (!fs_write_sector(f->drive_id, f->dir_entry_lba, close_buf))
        return false;
    f->open = false;
    return true;
}

/* a new, empty folder called name in dir_cluster */
static bool mkdir_in(uint8_t drive_id, uint16_t dir_cluster, const char *name,
                     uint16_t *out_cluster) {
    if (drive_id == DRIVE_NET0)
        return netfs_mkdir(dir_cluster, name, out_cluster);
    if (drive_id == DRIVE_CD0)
        return false;
    uint16_t cluster = fat_alloc(drive_id);
    if (cluster == 0)
        return false;
    zero_cluster(drive_id, cluster);
    dir_entry_t e;
    stamp_new(&e, ATTR_DIRECTORY, cluster);

    uint8_t dir_block[512];
    memset(dir_block, 0, 512);
    dir_entry_t *dot = (dir_entry_t *)dir_block;
    dot[0] = e;
    memcpy(dot[0].name, ".          ", 11);
    dot[1] = e;
    memcpy(dot[1].name, "..         ", 11);
    dot[1].cluster_lo = dir_cluster;
    if (!fs_write_sector(drive_id, fat_cluster_to_lba(drive_id, cluster),
                         dir_block)) {
        fat_free_chain(drive_id, cluster);
        return false;
    }

    uint32_t lba;
    int idx;
    if (!make_entry(drive_id, dir_cluster, name, &e, &lba, &idx)) {
        fat_free_chain(drive_id, cluster);
        return false;
    }
    if (out_cluster)
        *out_cluster = cluster;
    return true;
}

bool fs_mkdir(const char *path) {
    g_fs_rev++;
    uint8_t drive_id;
    uint16_t dir_cluster;
    char name83[12], leaf[FS_NAME_SZ];
    bool ex;
    if (!resolve_ex(path, &drive_id, &dir_cluster, name83, leaf, &ex) || ex)
        return false;
    return mkdir_in(drive_id, dir_cluster, leaf, NULL);
}

/* Rename the entry name83 in a folder to new_name */
static bool rename_in(uint8_t drive_id, uint16_t dir_cluster,
                      const char *name83, const char *new_name) {
    char t[FS_NAME_SZ];
    if (!name_trim(new_name, t) || strcmp(t, ".") == 0 || strcmp(t, "..") == 0)
        return false;
    for (int i = 0; t[i]; i++)
        if (!fs_long_char_ok(t[i]))
            return false;

    dir_entry_t e;
    uint32_t lba, olba;
    int idx, oidx;
    if (!find83(drive_id, dir_cluster, name83, &e, &lba, &idx))
        return false;
    dir_entry_t other;
    if (lookup(drive_id, dir_cluster, t, &other, NULL, &olba, &oidx) &&
        !(olba == lba && oidx == idx))
        return false;

    g_fs_rev++;
    if (drive_id == DRIVE_NET0)
        return netfs_rename(dir_cluster, name83, dir_cluster, t);
    if (drive_id == DRIVE_CD0)
        return false;
    uint8_t cf;
    bool lfn = needs_lfn(t, &cf);
    lfn_clear(drive_id, dir_cluster, name83);

    if (!lfn) {
        uint8_t buf[512];
        if (!fs_read_sector(drive_id, lba, buf))
            return false;
        dir_entry_t *d = &((dir_entry_t *)buf)[idx];
        fs_make_83(t, (char *)d->name);
        d->attr = e.attr;
        d->reserved =
            (uint8_t)((d->reserved & ~(CASE_LOWER_BASE | CASE_LOWER_EXT)) | cf);
        return fs_write_sector(drive_id, lba, buf);
    }

    if (!free_slot(drive_id, lba, idx))
        return false;
    dir_entry_t ne = e;
    uint32_t nlba;
    int nidx;
    if (make_entry(drive_id, dir_cluster, t, &ne, &nlba, &nidx))
        return true;
    uint8_t buf[512];
    if (fs_read_sector(drive_id, lba, buf)) {
        ((dir_entry_t *)buf)[idx] = e;
        fs_write_sector(drive_id, lba, buf);
    }
    return false;
}

bool fs_rename(const char *path, const char *new_name) {
    g_fs_rev++;
    if (path_is_protected(path))
        return false;
    uint8_t drive_id;
    uint16_t dir_cluster;
    char name83[12], leaf[FS_NAME_SZ];
    bool ex;
    if (!resolve_ex(path, &drive_id, &dir_cluster, name83, leaf, &ex) || !ex)
        return false;

    char tmp_name[13];
    int ni = 0;
    for (int i = 0; i < 8 && name83[i] != ' '; i++)
        tmp_name[ni++] = name83[i];
    tmp_name[ni] = '\0';
    if (path_is_protected(tmp_name))
        return false;
    return rename_in(drive_id, dir_cluster, name83, new_name);
}

bool fs_delete(const char *path) {
    g_fs_rev++;
    if (path_is_protected(path))
        return false;
    uint8_t drive_id;
    uint16_t dir_cluster;
    char name83[12], leaf[FS_NAME_SZ];
    bool ex;
    if (!resolve_ex(path, &drive_id, &dir_cluster, name83, leaf, &ex) || !ex)
        return false;
    if (drive_id == DRIVE_NET0)
        return netfs_delete(dir_cluster, name83);
    if (drive_id == DRIVE_CD0)
        return false;
    lfn_clear(drive_id, dir_cluster, name83);
    modify_ctx ctx = {name83, false, 0};
    dir_iterate(drive_id, dir_cluster, modify_cb, &ctx);
    return ctx.done;
}

bool fs_rmdir(const char *path) {
    g_fs_rev++;
    if (path_is_protected(path))
        return false;
    uint8_t drive_id;
    uint16_t dir_cluster;
    char name83[12], leaf[FS_NAME_SZ];
    bool ex;
    if (!resolve_ex(path, &drive_id, &dir_cluster, name83, leaf, &ex) || !ex)
        return false;
    dir_entry_t entry;
    if (!fs_find_in_dir(drive_id, dir_cluster, name83, &entry))
        return false;
    if (!(entry.attr & ATTR_DIRECTORY))
        return false;
    if (!fs_is_dir_empty(drive_id, entry.cluster_lo))
        return false;
    if (drive_id == DRIVE_NET0)
        return netfs_rmdir(dir_cluster, name83, false);
    if (drive_id == DRIVE_CD0)
        return false;
    lfn_clear(drive_id, dir_cluster, name83);
    modify_ctx ctx = {name83, false, 2};
    dir_iterate(drive_id, dir_cluster, modify_cb, &ctx);
    return ctx.done;
}

bool fs_rm_rf(const char *path) {
    g_fs_rev++;
    if (path_is_protected(path))
        return false;
    uint8_t drive_id;
    uint16_t dir_cluster;
    char name83[12], leaf[FS_NAME_SZ];
    bool ex;
    if (!resolve_ex(path, &drive_id, &dir_cluster, name83, leaf, &ex) || !ex)
        return false;
    dir_entry_t entry;
    if (!fs_find_in_dir(drive_id, dir_cluster, name83, &entry))
        return false;
    if (!(entry.attr & ATTR_DIRECTORY))
        return false;
    if (drive_id == DRIVE_NET0)
        return netfs_rmdir(dir_cluster, name83, true);
    if (drive_id == DRIVE_CD0)
        return false;

    fs_wipe_cluster(drive_id, entry.cluster_lo);
    lfn_clear(drive_id, dir_cluster, name83);
    uint32_t lba;
    int idx;
    if (!find83(drive_id, dir_cluster, name83, NULL, &lba, &idx))
        return false;
    return free_slot(drive_id, lba, idx);
}

static bool copy_bytes(fat_file_t *src, fat_file_t *dst) {
    uint8_t buf[1024];
    int n;
    bool ok = true;
    while (ok && (n = fs_read(src, buf, sizeof(buf))) > 0)
        ok = fs_write(dst, buf, n) == n;
    return fs_close(dst) && ok && n == 0;
}

static bool copy_file_to(fat_file_t *src, uint8_t dst_drive,
                         uint16_t dst_dir_cluster, const char *name) {
    fs_seek(src, 0);
    if (dst_drive == DRIVE_NET0) {
        fat_file_t dst;
        return netfs_create(&dst, dst_dir_cluster, name) &&
               copy_bytes(src, &dst);
    }
    if (dst_drive == DRIVE_CD0)
        return false;
    uint16_t cluster = fat_alloc(dst_drive);
    if (cluster == 0)
        return false;
    dir_entry_t e;
    stamp_new(&e, ATTR_ARCHIVE, cluster);
    uint32_t lba;
    int idx;
    if (!make_entry(dst_drive, dst_dir_cluster, name, &e, &lba, &idx)) {
        fat_free_chain(dst_drive, cluster);
        return false;
    }

    fat_file_t dst;
    memset(&dst, 0, sizeof(fat_file_t));
    dst.entry = e;
    dst.dir_entry_lba = lba;
    dst.dir_entry_idx = idx;
    dst.cur_cluster = cluster;
    dst.dir_cluster = dst_dir_cluster;
    dst.open = true;
    dst.drive_id = dst_drive;

    uint8_t buf[512];
    int n;
    while ((n = fs_read(src, buf, sizeof(buf))) > 0) {
        if (fs_write(&dst, buf, n) != n) {
            fs_close(&dst);
            return false;
        }
    }
    fs_close(&dst);
    return true;
}

static bool copy_dir_cluster(uint8_t src_drive, uint16_t src_cluster,
                             uint8_t dst_drive, uint16_t dst_dir_cluster);

typedef struct {
    uint8_t src_drive;
    uint8_t dst_drive;
    uint16_t dst_dir_cluster;
    bool ok;
    uint16_t src_cluster;
} copy_dir_ctx;

static bool copy_entry_cb(uint8_t drive_id, dir_entry_t *e, const char *lname,
                          uint32_t lba, int idx, void *user) {
    copy_dir_ctx *ctx = user;
    char name[FS_NAME_SZ];
    if (lname)
        strcpy(name, lname);
    else
        fs_entry_name(e, name);

    if (e->attr & ATTR_DIRECTORY) {
        uint16_t nc;
        if (!mkdir_in(ctx->dst_drive, ctx->dst_dir_cluster, name, &nc) ||
            !copy_dir_cluster(ctx->src_drive, e->cluster_lo, ctx->dst_drive,
                              nc)) {
            ctx->ok = false;
            return false;
        }
        return true;
    }
    fat_file_t src;
    memset(&src, 0, sizeof(src));
    src.entry = *e;
    src.cur_cluster = e->cluster_lo;
    src.dir_entry_lba = lba;
    src.dir_entry_idx = idx;
    src.open = true;
    src.drive_id = drive_id;
    if (drive_id == DRIVE_NET0 && /* (a download: it needs opening) */
        !netfs_open(&src, ctx->src_cluster, (const char *)e->name)) {
        ctx->ok = false;
        return false;
    }
    bool ok = copy_file_to(&src, ctx->dst_drive, ctx->dst_dir_cluster, name);
    if (drive_id == DRIVE_NET0)
        fs_close(&src);
    ctx->ok = ctx->ok && ok;
    return ok;
}

static bool copy_dir_cluster(uint8_t src_drive, uint16_t src_cluster,
                             uint8_t dst_drive, uint16_t dst_dir_cluster) {
    copy_dir_ctx ctx = {src_drive, dst_drive, dst_dir_cluster, true,
                        src_cluster};
    skipdot_ctx sk = {copy_entry_cb, &ctx};
    bool ok = dir_iterate(src_drive, src_cluster, skipdot_cb, &sk);
    return ok && ctx.ok;
}

bool fs_copy_file(const char *src_path, const char *dst_path) {
    fat_file_t src;
    if (!fs_open(src_path, &src))
        return false;
    uint8_t dst_drive;
    uint16_t dst_dir;
    char dst83[12], leaf[FS_NAME_SZ];
    bool ex;
    bool ok = resolve_ex(dst_path, &dst_drive, &dst_dir, dst83, leaf, &ex) &&
              !ex && copy_file_to(&src, dst_drive, dst_dir, leaf);
    if (src.drive_id == DRIVE_NET0)
        fs_close(&src);
    src.open = false; // read only
    return ok;
}

static bool move_entry(uint8_t drive, uint16_t src_dir, const char *src83,
                       uint16_t dst_dir, const char *dst_name,
                       dir_entry_t *moved) {
    if (drive == DRIVE_NET0)
        return netfs_rename(src_dir, src83, dst_dir, dst_name);
    dir_entry_t e;
    uint32_t lba, nlba;
    int idx, nidx;
    if (!find83(drive, src_dir, src83, &e, &lba, &idx))
        return false;
    dir_entry_t ne = e;
    if (!make_entry(drive, dst_dir, dst_name, &ne, &nlba, &nidx))
        return false;
    lfn_clear(drive, src_dir, src83);
    if (!free_slot(drive, lba, idx))
        return false;
    if (moved)
        *moved = ne;
    return true;
}

bool fs_move_file(const char *src_path, const char *dst_path) {
    if (path_is_protected(src_path))
        return false;

    uint8_t src_drive, dst_drive;
    uint16_t src_dir, dst_dir;
    char src83[12], dst83[12], sleaf[FS_NAME_SZ], dleaf[FS_NAME_SZ];
    bool sex, dex;

    if (!resolve_ex(src_path, &src_drive, &src_dir, src83, sleaf, &sex) || !sex)
        return false;
    if (!resolve_ex(dst_path, &dst_drive, &dst_dir, dst83, dleaf, &dex))
        return false;

    dir_entry_t src_entry;
    if (!fs_find_in_dir(src_drive, src_dir, src83, &src_entry))
        return false;
    if (src_entry.attr & ATTR_DIRECTORY)
        return false;

    if (src_drive == dst_drive && src_dir == dst_dir)
        return rename_in(src_drive, src_dir, src83, dleaf);
    if (dex)
        return false;
    g_fs_rev++;
    if (src_drive == dst_drive)
        return move_entry(src_drive, src_dir, src83, dst_dir, dleaf, NULL);

    if (!fs_copy_file(src_path, dst_path))
        return false;
    return fs_delete(src_path);
}

bool fs_copy_dir(const char *src_path, const char *dst_path) {
    if (path_is_protected(src_path))
        return false;

    dir_entry_t src_entry;
    if (!fs_find(src_path, &src_entry))
        return false;
    if (!(src_entry.attr & ATTR_DIRECTORY))
        return false;

    uint8_t src_drive, dst_drive;
    uint16_t src_dir, dst_dir;
    char src83[12], dst83[12], sleaf[FS_NAME_SZ], dleaf[FS_NAME_SZ];
    bool sex, dex;
    if (!resolve_ex(dst_path, &dst_drive, &dst_dir, dst83, dleaf, &dex) || dex)
        return false;
    if (!resolve_ex(src_path, &src_drive, &src_dir, src83, sleaf, &sex))
        return false;

    g_fs_rev++;
    uint16_t nc;
    if (!mkdir_in(dst_drive, dst_dir, dleaf, &nc))
        return false;
    if (!copy_dir_cluster(src_drive, src_entry.cluster_lo, dst_drive, nc)) {
        fs_rm_rf(dst_path);
        return false;
    }
    return true;
}

bool fs_move_dir(const char *src_path, const char *dst_path) {
    if (path_is_protected(src_path))
        return false;

    uint8_t src_drive, dst_drive;
    uint16_t src_dir, dst_dir;
    char src83[12], dst83[12], sleaf[FS_NAME_SZ], dleaf[FS_NAME_SZ];
    bool sex, dex;
    uint8_t sector_buf[512];

    if (!resolve_ex(src_path, &src_drive, &src_dir, src83, sleaf, &sex) || !sex)
        return false;
    if (!resolve_ex(dst_path, &dst_drive, &dst_dir, dst83, dleaf, &dex))
        return false;

    dir_entry_t src_entry;
    if (!fs_find_in_dir(src_drive, src_dir, src83, &src_entry))
        return false;
    if (!(src_entry.attr & ATTR_DIRECTORY))
        return false;

    if (src_drive == dst_drive && src_dir == dst_dir)
        return rename_in(src_drive, src_dir, src83, dleaf);
    if (dex)
        return false;

    if (src_drive == dst_drive) {
        uint16_t c = dst_dir;
        for (int guard = 0; c != 0 && guard < 256; guard++) {
            if (c == src_entry.cluster_lo)
                return false;
            dir_entry_t up;
            if (!fs_find_in_dir(src_drive, c, "..         ", &up))
                break;
            c = up.cluster_lo;
        }
        g_fs_rev++;
        if (!move_entry(src_drive, src_dir, src83, dst_dir, dleaf, NULL))
            return false;
        if (src_drive == DRIVE_NET0)
            return true;

        uint32_t dotdot_lba =
            fat_cluster_to_lba(src_drive, src_entry.cluster_lo);
        if (!fs_read_sector(src_drive, dotdot_lba, sector_buf))
            return true;
        dir_entry_t *dot_entries = (dir_entry_t *)sector_buf;
        for (int i = 0; i < 16; i++) {
            if (dot_entries[i].name[0] == '.' &&
                dot_entries[i].name[1] == '.') {
                dot_entries[i].cluster_lo = dst_dir;
                break;
            }
        }
        fs_write_sector(src_drive, dotdot_lba, sector_buf);
        return true;
    }

    if (!fs_copy_dir(src_path, dst_path))
        return false;
    return fs_rm_rf(src_path);
}

bool fs_set_hidden(const char *path, bool hidden) {
    uint8_t drive_id;
    uint16_t dir_cluster;
    char name83[12], leaf[FS_NAME_SZ];
    bool ex;
    uint8_t sector_buf[512];
    if (!resolve_ex(path, &drive_id, &dir_cluster, name83, leaf, &ex) || !ex)
        return false;
    uint32_t lba;
    int idx;
    if (!find83(drive_id, dir_cluster, name83, NULL, &lba, &idx))
        return false;
    if (!fs_read_sector(drive_id, lba, sector_buf))
        return false;
    dir_entry_t *entries = (dir_entry_t *)sector_buf;
    if (hidden)
        entries[idx].attr |= ATTR_HIDDEN;
    else
        entries[idx].attr &= ~ATTR_HIDDEN;
    return fs_write_sector(drive_id, lba, sector_buf);
}

bool fs_set_attr(const char *path, uint8_t attr) {
    uint8_t drive_id;
    uint16_t dir_cluster;
    char name83[12], leaf[FS_NAME_SZ];
    bool ex;
    uint8_t sector_buf[512];
    if (!resolve_ex(path, &drive_id, &dir_cluster, name83, leaf, &ex) || !ex)
        return false;
    uint32_t lba;
    int idx;
    if (!find83(drive_id, dir_cluster, name83, NULL, &lba, &idx))
        return false;
    if (!fs_read_sector(drive_id, lba, sector_buf))
        return false;
    dir_entry_t *entries = (dir_entry_t *)sector_buf;
    entries[idx].attr = (uint8_t)((attr & ~(ATTR_DIRECTORY | ATTR_VOLUME_ID)) |
                                  (entries[idx].attr & ATTR_DIRECTORY));
    return fs_write_sector(drive_id, lba, sector_buf);
}

bool fs_is_hidden(const char *path) {
    dir_entry_t de;
    if (!fs_find(path, &de))
        return false;
    return (de.attr & ATTR_HIDDEN) != 0;
}

// name checks
bool fs_name_char_ok(char c) {
    if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
        (c >= '0' && c <= '9'))
        return true;
    const char *ok = "!#$%&'()-@^_`{}~";
    for (int i = 0; ok[i]; i++)
        if (c == ok[i])
            return true;
    return false;
}

bool fs_new_name_char_ok(char c) {
    if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
        (c >= '0' && c <= '9'))
        return true;
    return c && strchr(".-_#$%&+=@!~()[]{}", c) != NULL;
}

/* a name typed by the user */
bool fs_validate_name(const char *n, bool is_dir, const char **err) {
    (void)is_dir;
    char t[FS_NAME_SZ];
    if (!n || !n[0]) {
        *err = "Name cannot be empty.";
        return false;
    }
    int len = (int)strlen(n);
    if (len > FS_NAME_MAX) {
        *err = "Name too long (max 63).";
        return false;
    }
    if (!name_trim(n, t)) {
        *err = "Name cannot be empty.";
        return false;
    }
    if (strcmp(t, ".") == 0 || strcmp(t, "..") == 0) {
        *err = "Name not allowed.";
        return false;
    }
    for (int i = 0; n[i]; i++)
        if (!fs_new_name_char_ok(n[i])) {
            *err = n[i] == ' ' ? "No spaces in names (use _ or -)."
                               : "Only letters, digits and . - _ # $ % & + "
                                 "= @ ! ~ ( ) [ ] { }";
            return false;
        }
    return true;
}
