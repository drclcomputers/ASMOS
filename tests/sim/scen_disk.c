/* Disk Manager's engines: ScanDisk (fs/scandisk.h) on a damaged volume,
 * read-only while it checks, fixes that leave every good file as it was,
 * and a power cut at each write of a fix; Disk Copy (fs/diskcopy.h) */
#include "extapps/diskmgr/dm.h"
#include "extapps/diskmgr/scandisk.h"
#include "fs/fat_io.h"
#include "fs/install.h"
#include "scen.h"
#include "shell/cli.h"

extern void sim_disk_blank(int u, uint32_t n, const char *model);
extern void sim_disk_bad(int u, uint32_t lba);
extern uint8_t *sim_disk_data(int u);
extern int g_sim_write_limit;
extern int g_ata_writes;

static uint8_t s_buf[65536];

static uint8_t pat(uint32_t seed, uint32_t i) {
    return (uint8_t)(seed * 31 + i * 7 + (i >> 9));
}

static bool make(const char *path, uint32_t size, uint32_t seed) {
    fat_file_t f;
    if (!fs_create(path, &f))
        return false;
    for (uint32_t i = 0; i < size; i++)
        s_buf[i] = pat(seed, i);
    int n = fs_write(&f, s_buf, (int)size);
    fs_close(&f);
    return n == (int)size;
}

/* the file reads as the pattern (from: where in the pattern it starts) */
static bool same(const char *path, uint32_t size, uint32_t seed) {
    fat_file_t f;
    if (!fs_open(path, &f))
        return false;
    int n = fs_read(&f, s_buf, sizeof s_buf);
    fs_close(&f);
    if (n != (int)size)
        return false;
    for (uint32_t i = 0; i < size; i++)
        if (s_buf[i] != pat(seed, i))
            return false;
    return true;
}

typedef struct {
    uint32_t lba;
    int idx;
    uint16_t first;
} ent_t;

static ent_t where(const char *path) {
    ent_t e = {0};
    fat_file_t f;
    if (fs_open(path, &f)) {
        e.lba = f.dir_entry_lba;
        e.idx = f.dir_entry_idx;
        e.first = f.entry.cluster_lo;
        fs_close(&f);
    }
    return e;
}

static void set_size(uint8_t d, ent_t e, uint32_t size) {
    static uint8_t sec[512];
    fs_read_sector(d, e.lba, sec);
    ((dir_entry_t *)sec)[e.idx].file_size = size;
    fs_write_sector(d, e.lba, sec);
}

static uint16_t nth_c(uint8_t d, uint16_t c, int n) {
    while (--n > 0)
        c = fat_get(d, c);
    return c;
}

static int run(scandisk_t *s, uint8_t d, bool surface) {
    if (sd_begin(s, d, surface))
        return -1;
    int p = 0, steps = 0;
    while ((p = sd_step(s)) >= 0 && p < 100 && steps < 200000)
        steps++;
    return p;
}

static int count(const scandisk_t *s, int kind) {
    int n = 0;
    for (int i = 0; i < s->nissues; i++)
        n += s->issue[i].kind == kind;
    return n;
}

static void list(const scandisk_t *s) {
    char b[100], l[80];
    for (int i = 0; i < s->nissues; i++) {
        sd_describe(&s->issue[i], l, sizeof l);
        snprintf(b, sizeof b, "      %s\n", l);
        wr(1, b);
    }
}

/* the damage: A and B cross-linked (B's own tail lost), C's size too big,
 * D's chain broken (its tail lost), E's a loop, F's size too small, three
 * clusters lost on their own, the second FAT not the first */
static uint32_t cs; /* the cluster's size */
static void damage(uint8_t d) {
    ent_t a = where("/HDB/A.BIN"), b = where("/HDB/B.BIN");
    fat_set(d, b.first, nth_c(d, a.first, 2));
    set_size(d, where("/HDB/C.BIN"), 5 * cs);
    ent_t e = where("/HDB/D.BIN");
    uint16_t far = (uint16_t)(g_drives[d].cluster_count); /* (free) */
    fat_set(d, nth_c(d, e.first, 2), far);
    e = where("/HDB/SUB/E.BIN");
    fat_set(d, nth_c(d, e.first, 3), e.first);
    set_size(d, where("/HDB/F.BIN"), 10);
    uint16_t l1 = fat_alloc(d), l2 = fat_alloc(d), l3 = fat_alloc(d);
    fat_set(d, l1, l2);
    fat_set(d, l2, l3);
    static uint8_t sec[512];
    fat_vol_t *v = &g_drives[d];
    uint32_t lba = v->fat_lba + 2 * v->bpb.sectors_per_fat - 1;
    fs_read_sector(d, lba, sec);
    sec[100] ^= 0x5A;
    fs_write_sector(d, lba, sec);
    fat_cache_drop(d);
}

static bool good_files(void) {
    return same("/HDB/A.BIN", 3 * cs, 1) && same("/HDB/G.TXT", 100, 7) &&
           same("/HDB/SUB/H.TXT", 2 * cs + 5, 8);
}

static void build(uint8_t d) {
    sim_disk_blank(1, 32768, "SIM DISK B");
    inst_erase_label(1, "SCAN", NULL, NULL);
    fs_rescan_volumes();
    cs = g_drives[d].bpb.sectors_per_cluster * 512;
    make("/HDB/A.BIN", 3 * cs, 1);
    make("/HDB/B.BIN", 3 * cs, 2);
    make("/HDB/C.BIN", cs, 3);
    make("/HDB/D.BIN", 3 * cs, 4);
    fs_mkdir("/HDB/SUB");
    make("/HDB/SUB/E.BIN", 3 * cs, 5);
    make("/HDB/F.BIN", 3 * cs, 6);
    make("/HDB/G.TXT", 100, 7);
    make("/HDB/SUB/H.TXT", 2 * cs + 5, 8);
}

static scandisk_t s_sd;
static uint8_t s_snap[32768 * 512];

static int scandisk(void) {
    int fails = 0;
    char b[200];
    const uint8_t d = DRIVE_HDB;
    scandisk_t *s = &s_sd;
    build(d);
    T("a volume on disk 2 (HDB)", fs_drive_mounted(d) && cs >= 512);
    T("clean: no problems", run(s, d, true) == 100 && s->nissues == 0 &&
                                s->files == 8 && s->dirs == 1);
    sd_end(s);

    damage(d);
    int w0 = g_ata_writes;
    T("checking: begun", !sd_begin(s, d, false));
    sd_step(s);
    fat_file_t f;
    T("while it checks, the volume can't be written",
      !fs_create("/HDB/NEW.TXT", &f) && fs_create("/HDA/SDTEST.TXT", &f));
    fs_close(&f);
    fs_delete("/HDA/SDTEST.TXT");
    w0 = g_ata_writes;
    int p;
    while ((p = sd_step(s)) >= 0 && p < 100) {
    }
    T("... the check wrote nothing", p == 100 && g_ata_writes == w0);
    T("... then writing works again", make("/HDA/SDTEST.TXT", 10, 1));
    fs_delete("/HDA/SDTEST.TXT");
    list(s);
    T("found: the FAT copies", count(s, SD_FAT_COPIES) == 1);
    T("found: B cross-linked (with A)",
      count(s, SD_CROSS) == 1 && strstr(s->issue[1].path, "B.BIN"));
    T("found: C's size, F's clusters past it",
      count(s, SD_SIZE_BIG) == 1 && count(s, SD_SIZE_SMALL) == 1);
    T("found: D broken, E a loop (in SUB)",
      count(s, SD_BAD_CHAIN) == 1 && count(s, SD_LOOP) == 1);
    T("found: three lost chains, six clusters",
      count(s, SD_LOST) == 3 && s->lost_clusters == 6);
    T("the good files untouched", good_files());

    memcpy(s_snap, sim_disk_data(1), sizeof s_snap);
    scandisk_t kept = *s;
    const char *e = sd_fix(s, true);
    T("fixed", e == NULL);
    sd_end(s);
    T("checked again: nothing", run(s, d, true) == 100 && s->nissues == 0);
    list(s);
    sd_end(s);
    T("the good files as they were", good_files());
    T("B: its first cluster, then its copy of A's", ({
          bool ok = fs_open("/HDB/B.BIN", &f);
          int n = ok ? fs_read(&f, s_buf, sizeof s_buf) : 0;
          if (ok)
              fs_close(&f);
          ok = n == (int)(3 * cs);
          for (uint32_t i = 0; ok && i < cs; i++)
              ok = s_buf[i] == pat(2, i);
          for (uint32_t i = cs; ok && i < 3 * cs; i++)
              ok = s_buf[i] == pat(1, i);
          ok &&where("/HDB/B.BIN").first != where("/HDB/A.BIN").first;
      }));
    T("C: one cluster; F: 10 bytes; D: two clusters; E: three",
      same("/HDB/C.BIN", cs, 3) && same("/HDB/F.BIN", 10, 6) &&
          same("/HDB/D.BIN", 2 * cs, 4) && same("/HDB/SUB/E.BIN", 3 * cs, 5));
    T("the lost ones: FILE0000..0002.CHK", ({
          fat_file_t g;
          bool ok = fs_open("/HDB/FILE0002.CHK", &g);
          if (ok)
              fs_close(&g);
          ok &&where("/HDB/FILE0000.CHK").first;
      }));

    /* a power cut after each write of the fix: no worse than lost
     * clusters, a size, the FAT copies; the good files as they were; a
     * fix after it finishes the job */
    int total = 0;
    memcpy(sim_disk_data(1), s_snap, sizeof s_snap);
    fat_cache_drop(d);
    *s = kept;
    w0 = g_ata_writes;
    sd_fix(s, true);
    total = g_ata_writes - w0;
    snprintf(b, sizeof b, "    the fix: %d writes\n", total);
    wr(1, b);
    int bad_cuts = 0, unfixed = 0, lost_files = 0;
    for (int k = 0; k < total; k++) {
        memcpy(sim_disk_data(1), s_snap, sizeof s_snap);
        fat_cache_drop(d);
        *s = kept;
        g_sim_write_limit = k;
        sd_fix(s, true);
        g_sim_write_limit = -1;
        fat_cache_drop(d);
        run(s, d, false);
        for (int i = 0; i < s->nissues; i++) {
            int kd = s->issue[i].kind;
            bool before = kd == SD_CROSS ? !!strstr(s->issue[i].path, "B.BIN")
                          : kd == SD_BAD_CHAIN
                              ? !!strstr(s->issue[i].path, "D.BIN")
                          : kd == SD_LOOP ? !!strstr(s->issue[i].path, "E.BIN")
                                          : true;
            bad_cuts += !before;
        }
        sd_end(s);
        lost_files += !good_files();
        sd_fix(s, true);
        sd_end(s);
        run(s, d, false);
        unfixed += s->nissues != 0;
        sd_end(s);
    }
    snprintf(b, sizeof b, "    cuts: new damage %d, good files hurt %d, %d\n",
             bad_cuts, lost_files, unfixed);
    wr(1, b);
    T("cut at each write: no new cross-links, chains, loops", bad_cuts == 0);
    T("... the good files as they were", lost_files == 0);
    T("... fixed by the next ScanDisk", unfixed == 0);

    /* the surface: a bad sector in a free cluster (marked bad) and in A
     * (reported; left) */
    memcpy(sim_disk_data(1), s_snap, sizeof s_snap);
    fat_cache_drop(d);
    sd_fix(&kept, true);
    fat_vol_t *v = &g_drives[d];
    uint16_t freec = (uint16_t)(v->cluster_count - 2);
    uint16_t ac = nth_c(d, where("/HDB/A.BIN").first, 2);
    sim_disk_bad(1, v->base_lba + fat_cluster_to_lba(d, freec) + 0);
    sim_disk_bad(1, v->base_lba + fat_cluster_to_lba(d, ac) + 0);
    T("the surface: two unreadable clusters",
      run(s, d, true) == 100 && count(s, SD_UNREADABLE) == 2 &&
          s->bad_clusters == 2);
    list(s);
    T("fixed: the free one marked bad, A's left",
      !sd_fix(s, true) && fat_get(d, freec) == FAT16_BAD &&
          fat_get(d, ac) != FAT16_BAD);
    sd_end(s);
    T("again: only A's",
      run(s, d, true) == 100 && s->nissues == 1 && s->issue[0].in_use);
    sd_end(s);
    sim_disk_bad(-1, 0);

    /* a floppy (FAT12): lost and cross-linked, fixed */
    extern void fdc_insert(int);
    fdc_insert(1440);
    static char o[512];
    o[0] = 0;
    cli_execute_command("format fdd0 /q SCANF", o, sizeof o);
    const uint8_t fd = DRIVE_FDD0;
    uint32_t fcs = g_drives[fd].bpb.sectors_per_cluster * 512;
    make("/FDD0/A.BIN", 3 * fcs, 11);
    make("/FDD0/B.BIN", 3 * fcs, 12);
    ent_t fa = where("/FDD0/A.BIN"), fb = where("/FDD0/B.BIN");
    fat_set(fd, nth_c(fd, fb.first, 2), nth_c(fd, fa.first, 3));
    uint16_t l = fat_alloc(fd);
    (void)l;
    fat_cache_drop(fd);
    T("floppy: cross-linked, lost", run(s, fd, true) == 100 &&
                                        count(s, SD_CROSS) == 1 &&
                                        count(s, SD_LOST) == 2);
    list(s);
    T("floppy: fixed", !sd_fix(s, false));
    sd_end(s);
    T("floppy: checked again, nothing; A as it was",
      run(s, fd, true) == 100 && s->nissues == 0 &&
          same("/FDD0/A.BIN", 3 * fcs, 11));
    sd_end(s);
    return fails;
}

/* Disk Copy: floppy -> image -> the other floppy; one drive with swaps;
 * disk -> disk; disk -> image -> disk; what it refuses */
extern uint8_t g_fdc_img[], g_fdcb_img[];
extern int g_fdcb_drive_type;
extern void fdc_insert_unit(int u, int kb);
extern void fdc_insert(int kb);
static uint8_t s_other[2880 * 512];
static diskcopy_t s_dc;

/* to the end; the floppy drive's disks swapped when it asks (the source
 * kept in s_other meanwhile) */
static int copy(diskcopy_t *c, int *swaps) {
    int p = 0, n = 0;
    while ((p = dc_step(c)) >= 0 && c->phase != DC_DONE && n++ < 400000) {
        if (c->phase == DC_SWAP_DST || c->phase == DC_SWAP_SRC) {
            static uint8_t t[2880 * 512];
            memcpy(t, g_fdc_img, sizeof t);
            memcpy(g_fdc_img, s_other, sizeof t);
            memcpy(s_other, t, sizeof t);
            fdc_insert_unit(0, 1440);
            (*swaps)++;
            dc_continue(c);
        }
    }
    return c->phase == DC_DONE ? 100 : p;
}

static bool disks_same(int a, int b, uint32_t sectors) {
    return !memcmp(sim_disk_data(a), sim_disk_data(b), (size_t)sectors * 512);
}

static void end(dc_end_t *e, dc_kind_t k, int unit, const char *path) {
    memset(e, 0, sizeof(*e));
    e->kind = k;
    e->unit = (uint8_t)unit;
    if (path)
        strcpy(e->path, path);
}

static int diskcopy(void) {
    int fails = 0;
    char b[200];
    diskcopy_t *c = &s_dc;
    int swaps = 0;
    static char o[512];

    /* a floppy with files */
    fdc_insert(1440);
    cli_execute_command("format fdd0 /q SOURCE", o, sizeof o);
    make("/FDD0/A.BIN", 20000, 21);
    fs_mkdir("/FDD0/SUB");
    make("/FDD0/SUB/B.TXT", 300, 22);
    fs_unmount(DRIVE_FDD0);
    fs_mount_drive(DRIVE_FDD0);
    T("a floppy with files", same("/FDD0/A.BIN", 20000, 21));

    /* to an image on HDA */
    memset(c, 0, sizeof(*c));
    end(&c->src, DC_FLOPPY, 0, NULL);
    end(&c->dst, DC_IMAGE, 0, "/HDA/FLOPPY.IMG");
    const char *e = dc_begin(c);
    T("floppy -> image: begun", !e);
    T("... the floppy can't be written meanwhile", ({
          fat_file_t f;
          !fs_create("/FDD0/NEW.TXT", &f);
      }));
    T("... done", copy(c, &swaps) == 100);
    T("... the image: every sector of the disk", ({
          fat_file_t f;
          bool ok =
              fs_open("/HDA/FLOPPY.IMG", &f) && f.entry.file_size == 1474560;
          static uint8_t sec[512];
          for (uint32_t i = 0; ok && i < 2880; i++)
              ok = fs_read(&f, sec, 512) == 512 &&
                   !memcmp(sec, g_fdc_img + i * 512, 512);
          fs_close(&f);
          ok;
      }));

    /* the image to the second floppy drive (a blank disk in it) */
    memset(g_fdcb_img, 0xF6, 2880 * 512);
    fdc_insert_unit(1, 1440);
    memset(c, 0, sizeof(*c));
    end(&c->src, DC_IMAGE, 0, "/HDA/FLOPPY.IMG");
    end(&c->dst, DC_FLOPPY, 1, NULL);
    c->verify = true;
    e = dc_begin(c);
    if (e)
        wr(1, e), wr(1, "\n");
    T("image -> FDD1 (verified)", !e && copy(c, &swaps) == 100);
    if (c->err)
        wr(1, c->err), wr(1, "\n");
    T("... the same as the first", !memcmp(g_fdc_img, g_fdcb_img, 2880 * 512));
    T("... its files there", fs_mount_drive(DRIVE_FDD1) &&
                                 same("/FDD1/SUB/B.TXT", 300, 22) &&
                                 same("/FDD1/A.BIN", 20000, 21));

    /* one drive: source, destination, source... */
    memset(s_other, 0, sizeof s_other);
    memset(c, 0, sizeof(*c));
    end(&c->src, DC_FLOPPY, 0, NULL);
    end(&c->dst, DC_FLOPPY, 0, NULL);
    c->verify = true;
    swaps = 0;
    static uint8_t orig[2880 * 512];
    memcpy(orig, g_fdc_img, sizeof orig);
    e = dc_begin(c);
    T("FDD0 -> FDD0: begun", !e);
    int r = copy(c, &swaps);
    snprintf(b, sizeof b, "    swaps: %d, buffer %u sectors\n", swaps,
             (unsigned)c->cap);
    wr(1, b);
    T("... done, with swaps", r == 100 && swaps >= 1);
    T("... the copy (in the drive now) the same",
      !memcmp(g_fdc_img, orig, sizeof orig) &&
          !memcmp(s_other, orig, sizeof orig));

    /* hard disks: disk 2 -> disk 3 (bigger) */
    sim_disk_blank(1, 16384, "SIM DISK B");
    e = inst_erase_label(1, "CLONE", NULL, NULL);
    if (e)
        wr(1, e), wr(1, "\n");
    sim_disk_blank(2, 24576, "SIM DISK C");
    fs_rescan_volumes();
    make("/HDB/A.BIN", 30000, 31);
    memset(c, 0, sizeof(*c));
    end(&c->src, DC_DISK, 1, NULL);
    end(&c->dst, DC_DISK, 2, NULL);
    c->verify = true;
    T("disk 2 -> disk 3: begun", !dc_begin(c));
    T("... disk 2's volume can't be written meanwhile", ({
          fat_file_t f;
          !fs_create("/HDB/NEW.TXT", &f);
      }));
    T("... done", copy(c, &swaps) == 100);
    T("... the same sectors", disks_same(1, 2, 16384));
    T("... its volume there (HDC), the file in it",
      fs_drive_mounted(DRIVE_HDC) && same("/HDC/A.BIN", 30000, 31) &&
          make("/HDB/AFTER.TXT", 5, 1));

    /* disk 2 -> an image on HDA -> disk 4 */
    sim_disk_blank(3, 16384, "SIM DISK D");
    memset(c, 0, sizeof(*c));
    end(&c->src, DC_DISK, 1, NULL);
    end(&c->dst, DC_IMAGE, 0, "/HDA/DISK2.IMG");
    T("disk 2 -> image", !dc_begin(c) && copy(c, &swaps) == 100);
    memset(c, 0, sizeof(*c));
    end(&c->src, DC_IMAGE, 0, "/HDA/DISK2.IMG");
    end(&c->dst, DC_DISK, 3, NULL);
    c->verify = true;
    T("image -> disk 4", !dc_begin(c) && copy(c, &swaps) == 100);
    T("... the same as disk 2", disks_same(1, 3, 16384));
    fs_delete("/HDA/DISK2.IMG");
    fs_delete("/HDA/FLOPPY.IMG");

    /* refused */
    memset(c, 0, sizeof(*c));
    end(&c->src, DC_DISK, 1, NULL);
    end(&c->dst, DC_DISK, 0, NULL);
    e = dc_begin(c);
    T("refused: over the disk ASMOS runs from", e && strstr(e, "ASMOS runs"));
    sim_disk_blank(3, 8192, "SIM DISK D");
    end(&c->dst, DC_DISK, 3, NULL);
    e = dc_begin(c);
    T("refused: a smaller disk", e && strstr(e, "smaller"));
    end(&c->dst, DC_IMAGE, 0, "/HDB/SELF.IMG");
    e = dc_begin(c);
    T("refused: the image on the disk copied", e && strstr(e, "being copied"));
    end(&c->src, DC_FLOPPY, 0, NULL);
    end(&c->dst, DC_IMAGE, 0, "/FDD0/SELF.IMG");
    e = dc_begin(c);
    T("refused: the image on the floppy copied", e && strstr(e, "floppy"));
    end(&c->src, DC_DISK, 1, NULL);
    end(&c->dst, DC_DISK, 1, NULL);
    e = dc_begin(c);
    T("refused: a disk onto itself", e && strstr(e, "same"));
    T("after all that: the volumes written again",
      make("/HDB/LAST.TXT", 5, 1) && make("/FDD0/LAST.TXT", 5, 1));
    return fails;
}

/* the window: disks and partitions, a check and a fix, a copy */
static control *by_text(window *w, const char *t) {
    for (control *c = w ? w->controls : NULL; c; c = c->next)
        if (c->text && !strcmp(c->text, t))
            return c;
    return NULL;
}
/* by the mouse: an app's handler runs as the app (its heap) */
static void click(control *c) {
    if (c) {
        sim_click(c->ax + 4, c->ay + 4);
        sim_frames(1);
    }
}
static void put32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)v, p[1] = (uint8_t)(v >> 8), p[2] = (uint8_t)(v >> 16),
    p[3] = (uint8_t)(v >> 24);
}
static void pentry(uint8_t *e, uint8_t type, uint32_t lba, uint32_t len,
                   bool active) {
    memset(e, 0, 16);
    e[0] = active ? 0x80 : 0;
    e[4] = type;
    put32(e + 8, lba);
    put32(e + 12, len);
}

static int diskmgr(void) {
    int fails = 0;
    char b[200];
    static uint8_t sec[512];
    /* disk 2: FAT, Linux; disk 3: one volume, damaged (as scandisk) */
    sim_disk_blank(1, 65536, "SIM DISK B");
    memset(sec, 0, 512);
    pentry(sec + 0x1BE, 0x06, 63, 30000, true);
    pentry(sec + 0x1CE, 0x83, 30063, 20000, false);
    sec[510] = 0x55, sec[511] = 0xAA;
    ata_write_sector(1, 0, sec);
    inst_format_volume(1, 63, 30000, "DATA", NULL, NULL);
    sim_disk_blank(2, 32768, "SIM DISK C");
    inst_erase_label(2, "SCAN", NULL, NULL);
    fs_rescan_volumes();
    T("HDB, HDC", fs_drive_mounted(DRIVE_HDB) && fs_drive_mounted(DRIVE_HDC));
    /* the damage, on HDC this time: build()'s files, then damage() */
    cs = g_drives[DRIVE_HDC].bpb.sectors_per_cluster * 512;
    make("/HDC/A.BIN", 3 * cs, 1);
    make("/HDC/B.BIN", 3 * cs, 2);
    {
        ent_t a = where("/HDC/A.BIN"), bb = where("/HDC/B.BIN");
        fat_set(DRIVE_HDC, bb.first, nth_c(DRIVE_HDC, a.first, 2));
        uint16_t l1 = fat_alloc(DRIVE_HDC);
        (void)l1;
        fat_cache_drop(DRIVE_HDC);
    }

    app_instance_t *app = sim_launch("Disk Manager");
    sim_frames(5);
    window *w = wm_focused_window();
    T("Disk Manager opens", app && w && !strcmp(w->title, "Disk Manager"));
    dm_t *h = app ? (dm_t *)app->state : NULL;
    int rows = h ? list_count(h->list) : 0;
    snprintf(b, sizeof b, "    %d rows\n", rows);
    wr(1, b);
    for (int i = 0; h && i < rows; i++) {
        snprintf(b, sizeof b, "    | %s\n", list_get(h->list, i));
        wr(1, b);
    }
    T("the disks, their partitions, the floppy drives",
      h && rows == 1 + 2 + 3 + 2 + 2 && strstr(list_get(h->list, 4), "HDB") &&
          strstr(list_get(h->list, 5), "Linux") &&
          strstr(list_get(h->list, 1), "primary master"));
    if (h) {
        list_set_sel(h->list, 4);
        h->list->handler(h->list, EV_CHANGE); /* (allocates nothing) */
    }
    sim_frames(3);
    sim_shot("diskmgr_disks");
    T("HDB picked: its sectors", h && strstr(ctl_text(h->info), "63 to"));

    /* ScanDisk on HDC: found; fixed (lost saved) */
    click(by_text(w, "ScanDisk..."));
    sim_frames(2);
    control *vol = NULL;
    for (control *c = w->controls; c; c = c->next)
        if (c->type == CTL_COMBO && list_count(c) &&
            strstr(list_get(c, 0), "HDA"))
            vol = c;
    for (int i = 0; vol && i < list_count(vol); i++)
        if (strstr(list_get(vol, i), "HDC"))
            list_set_sel(vol, i);
    click(by_text(w, "Check"));
    sim_frames(60);
    sim_shot("diskmgr_scan");
    control *msg = NULL;
    for (control *c = w->controls; c; c = c->next)
        if (c->type == CTL_LABEL && c->text && strstr(c->text, "problem"))
            msg = c;
    T("checked: three problems (cross-linked, two lost)",
      msg && strstr(ctl_text(msg), "3 problems"));
    click(by_text(w, "Fix..."));
    sim_frames(3);
    sim_shot("diskmgr_fix");
    sim_key(0x1C); /* Save */
    sim_frames(60);
    T("fixed, checked again: no problems",
      msg && strstr(ctl_text(msg), "Fixed") &&
          strstr(ctl_text(msg), "no problems"));
    T("... A as it was, the lost one saved",
      same("/HDC/A.BIN", 3 * cs, 1) && where("/HDC/FILE0000.CHK").lba);
    sim_shot("diskmgr_fixed");

    /* Copy Disk: FDD0 -> an image */
    static char o[512];
    cli_execute_command("format fdd0 /q COPYME", o, sizeof o);
    make("/FDD0/X.TXT", 100, 3);
    ctl_set_value(h->tabs, P_COPY);
    sim_frames(3);
    dm_t *cp = h;
    snprintf(b, sizeof b, "    nends %d, %s / %s\n", cp->nends,
             list_count(cp->from) ? list_get(cp->from, 0) : "-",
             list_count(cp->to) > 5 ? list_get(cp->to, 5) : "-");
    wr(1, b);
    T("Copy: FDD0, FDD1, three disks, an image",
      cp->nends == 6 && !strcmp(list_get(cp->from, 0), "FDD0") &&
          !strcmp(list_get(cp->to, 5), "Image file..."));
    strcpy(cp->dst_img, "/HDA/COPY.IMG");
    list_set_sel(cp->from, 0);
    list_set_sel(cp->to, 5);
    sim_shot("diskmgr_copy");
    click(cp->cgo);
    sim_frames(2);
    sim_key(0x1C); /* Yes */
    sim_frames(400);
    sim_shot("diskmgr_copied");
    snprintf(b, sizeof b, "    %s\n", ctl_text(cp->cmsg));
    wr(1, b);
    T("copied to COPY.IMG", strstr(ctl_text(cp->cmsg), "Done") && ({
                                dir_entry_t de;
                                fs_find("/HDA/COPY.IMG", &de) &&
                                    de.file_size == 1474560;
                            }));
    fs_delete("/HDA/COPY.IMG");

    /* Action > Format Disk...: Disk Manager, on its Format page */
    wm_close(w);
    sim_frames(3);
    T("Format Disk...: Disk Manager",
      appload_run_named("Disk Manager", "format"));
    sim_frames(3);
    window *fw = wm_focused_window();
    dm_t *fm = fw ? (dm_t *)fw->userdata : NULL;
    T("... on the Format page, FDD0 first",
      fm && !strcmp(fw->title, "Disk Manager") &&
          ctl_value(fm->tabs) == P_FORMAT && fm->nids >= 1 &&
          fm->ids[0] == DRIVE_FDD0);
    sim_shot("diskmgr_format");
    return fails;
}

int scen_disk(const char *name) {
    if (!strcmp(name, "diskmgr"))
        return diskmgr();
    if (!strcmp(name, "scandisk"))
        return scandisk();
    if (!strcmp(name, "diskcopy"))
        return diskcopy();
    return -1;
}
