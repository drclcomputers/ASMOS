// Copyright (c) 2026 @drclcomputers. All rights reserved.
//
// This work is licensed under the terms of the MIT license.
// For a copy, see <https://opensource.org/licenses/MIT>.

/* The system tools' kernel calls (os/appapi.h app_sys_api_t), under the
 * kernel's own names: code such as Disk Manager's engines builds the same
 * in the kernel's tests and in an app. Linked only where used. */

#include "extapps/shim_sys.h"

const ata_disk_t *ata_unit(uint8_t unit) { return A->sys->ata_unit(unit); }

int ata_unit_count(void) { return A->sys->ata_unit_count(); }

const char *ata_place_name(const ata_disk_t *d) {
    return A->sys->ata_place_name(d);
}

bool ata_read_sectors(uint8_t unit, uint32_t lba, uint8_t n, void *b) {
    return A->sys->ata_read_sectors(unit, lba, n, b);
}

bool ata_write_sectors(uint8_t unit, uint32_t lba, uint8_t n, const void *b) {
    return A->sys->ata_write_sectors(unit, lba, n, b);
}

int fs_list_partitions(uint8_t unit, fs_part_t *out, int max) {
    return A->sys->fs_list_partitions(unit, out, max);
}

bool fs_part_is_fat(uint8_t type) { return A->sys->fs_part_is_fat(type); }

const char *fs_part_type_name(uint8_t type) {
    return A->sys->fs_part_type_name(type);
}

bool fs_drive_mounted(uint8_t d) { return A->sys->fs_drive_mounted(d); }

bool fs_mount_drive(uint8_t d) { return A->sys->fs_mount_drive(d); }

void fs_unmount(uint8_t d) { A->sys->fs_unmount(d); }

void fs_unmount_unit(uint8_t unit) { A->sys->fs_unmount_unit(unit); }

void fs_rescan_volumes(void) { A->sys->fs_rescan_volumes(); }

uint8_t fs_hd_drive(int index) { return A->sys->fs_hd_drive(index); }

uint8_t fs_hd_find(uint8_t unit, uint32_t lba) {
    return A->sys->fs_hd_find(unit, lba);
}

bool fs_hd_where(uint8_t d, uint8_t *unit, uint32_t *lba, uint32_t *sectors) {
    return A->sys->fs_hd_where(d, unit, lba, sectors);
}

bool fs_is_hd(uint8_t d) { return A->sys->fs_is_hd(d); }

const char *fs_drive_label(uint8_t d) { return A->sys->fs_drive_label(d); }

bool fs_get_usage_drive(uint8_t d, uint32_t *total, uint32_t *used) {
    return A->sys->fs_get_usage_drive(d, total, used);
}

void fs_usage_invalidate(uint8_t d) { A->sys->fs_usage_invalidate(d); }

void fs_disk_busy(int src_unit, int dst_unit, uint8_t floppies) {
    A->sys->fs_disk_busy(src_unit, dst_unit, floppies);
}

void fs_volume_readonly(uint8_t d) { A->sys->fs_volume_readonly(d); }

bool fs_read_sector(uint8_t d, uint32_t lba, void *buf) {
    return A->sys->fs_read_sector(d, lba, buf);
}

bool fs_read_sectors(uint8_t d, uint32_t lba, int n, void *buf) {
    return A->sys->fs_read_sectors(d, lba, n, buf);
}

bool fs_write_sector(uint8_t d, uint32_t lba, const void *buf) {
    return A->sys->fs_write_sector(d, lba, buf);
}

bool fs_find(const char *path, dir_entry_t *out) {
    return A->sys->fs_find(path, out);
}

bool fs_open(const char *path, fat_file_t *f) {
    return A->sys->fs_open(path, f);
}

bool fs_create(const char *path, fat_file_t *f) {
    return A->sys->fs_create(path, f);
}

int fs_read(fat_file_t *f, void *buf, int len) {
    return A->sys->fs_read(f, buf, len);
}

int fs_write(fat_file_t *f, const void *buf, int len) {
    return A->sys->fs_write(f, buf, len);
}

bool fs_close(fat_file_t *f) { return A->sys->fs_close(f); }

bool fs_delete(const char *path) { return A->sys->fs_delete(path); }

bool fs_resolve_dir(const char *path, uint8_t *d, uint16_t *cluster) {
    return A->sys->fs_resolve_dir(path, d, cluster);
}

uint16_t fat_get(uint8_t d, uint16_t c) { return A->sys->fat_get(d, c); }

bool fat_set(uint8_t d, uint16_t c, uint16_t v) {
    return A->sys->fat_set(d, c, v);
}

uint16_t fat_alloc(uint8_t d) { return A->sys->fat_alloc(d); }

void fat_free_chain(uint8_t d, uint16_t c) { A->sys->fat_free_chain(d, c); }

void fat_cache_drop(uint8_t d) { A->sys->fat_cache_drop(d); }

uint32_t fat_cluster_to_lba(uint8_t d, uint16_t c) {
    return A->sys->fat_cluster_to_lba(d, c);
}

bool fdd_is_present(uint8_t u) { return A->sys->fdd_is_present(u); }

int fdd_drive_kind(uint8_t u) { return A->sys->fdd_drive_kind(u); }

int fdd_drive_formats(uint8_t u, int out[FDD_MAX_FORMATS]) {
    return A->sys->fdd_drive_formats(u, out);
}

int fdd_media(uint8_t u) { return A->sys->fdd_media(u); }

int fdd_detect(uint8_t u) { return A->sys->fdd_detect(u); }

uint32_t fdd_total_sectors(uint8_t u) { return A->sys->fdd_total_sectors(u); }

bool fdd_write_protected(uint8_t u) { return A->sys->fdd_write_protected(u); }

bool fdd_read_sector(uint8_t u, uint32_t lba, void *buf) {
    return A->sys->fdd_read_sector(u, lba, buf);
}

bool fdd_write_sector(uint8_t u, uint32_t lba, const void *buf) {
    return A->sys->fdd_write_sector(u, lba, buf);
}

bool fdd_flush(uint8_t u) { return A->sys->fdd_flush(u); }

void fdd_set_media(uint8_t u, int media) { A->sys->fdd_set_media(u, media); }

void fdd_forget_media(uint8_t u) { A->sys->fdd_forget_media(u); }

bool fdd_take_change(uint8_t u) { return A->sys->fdd_take_change(u); }

bool fdd_format_track(uint8_t u, uint8_t cyl, uint8_t head) {
    return A->sys->fdd_format_track(u, cyl, head);
}

bool fdformat_begin(fdformat_t *f, uint8_t d, int media, const char *label,
                    bool quick) {
    return A->sys->fdformat_begin(f, d, media, label, quick);
}

int fdformat_step(fdformat_t *f) { return A->sys->fdformat_step(f); }

const char *inst_change_parts(uint8_t d, const char *zip,
                              const inst_part_t *parts, int n, const bool *want,
                              inst_progress_fn cb, void *user) {
    return A->sys->inst_change_parts(d, zip, parts, n, want, cb, user);
}

const char *inst_copy_files_parts(uint8_t d, const char *kernel,
                                  const char *zip, const inst_part_t *parts,
                                  int n, const bool *want, inst_progress_fn cb,
                                  void *user) {
    return A->sys->inst_copy_files_parts(d, kernel, zip, parts, n, want, cb,
                                         user);
}

const char *inst_erase(uint8_t unit, inst_progress_fn cb, void *user) {
    return A->sys->inst_erase(unit, cb, user);
}

const char *inst_erase_label(uint8_t unit, const char *label,
                             inst_progress_fn cb, void *user) {
    return A->sys->inst_erase_label(unit, label, cb, user);
}

const char *inst_format_volume(uint8_t unit, uint32_t lba, uint32_t sectors,
                               const char *label, inst_progress_fn cb,
                               void *user) {
    return A->sys->inst_format_volume(unit, lba, sectors, label, cb, user);
}

bool inst_part_installed(uint8_t d, const inst_part_t *p) {
    return A->sys->inst_part_installed(d, p);
}

void inst_probe(uint8_t unit, inst_disk_t *out) {
    A->sys->inst_probe(unit, out);
}

void inst_probe_volume(uint8_t unit, const fs_part_t *p, inst_disk_t *out) {
    A->sys->inst_probe_volume(unit, p, out);
}

bool inst_read_network(uint8_t d) { return A->sys->inst_read_network(d); }

int inst_read_parts(const char *inf, inst_part_t *parts, int max) {
    return A->sys->inst_read_parts(inf, parts, max);
}

const char *inst_write_boot_at(uint8_t unit, uint32_t lba, int video) {
    return A->sys->inst_write_boot_at(unit, lba, video);
}

const char *inst_write_network(uint8_t d, bool on) {
    return A->sys->inst_write_network(d, on);
}

const char *inst_write_settings(uint8_t d, const inst_settings_t *set) {
    return A->sys->inst_write_settings(d, set);
}

const char *users_name_problem(const char *name) {
    return A->sys->users_name_problem(name);
}

const char *users_write_first(const char *root, const char *name,
                              const char *password) {
    return A->sys->users_write_first(root, name, password);
}

int video_mode_of(int size, int colors) {
    return A->sys->video_mode_of(size, colors);
}

bool video_mode_allowed(int mode) { return A->sys->video_mode_allowed(mode); }

const char *video_mode_name(int mode) { return A->sys->video_mode_name(mode); }

const char *video_mode_reason(int mode) {
    return A->sys->video_mode_reason(mode);
}

void desktop_refresh_apps_menu(void) { A->sys->refresh_apps_menu(); }

void desktop_fs_set_dirty(void) { A->sys->desktop_fs_set_dirty(); }

void sys_present(void) { A->sys->present(); }

void wd_busy(void) { A->sys->busy(); }

void sys_restart(void) { A->sys->restart(); }
