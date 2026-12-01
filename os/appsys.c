// Copyright (c) 2026 @drclcomputers. All rights reserved.
//
// This work is licensed under the terms of the MIT license.
// For a copy, see <https://opensource.org/licenses/MIT>.

/* The system tools' table (os/appapi.h app_sys_api_t): Disk Manager and
 * Setup, as .APPs, reach the disks through it. */

#include "config/config.h"
#include "config/video_cfg.h"
#include "drivers/gpu.h"
#include "fs/fat_io.h"
#include "lib/graphics.h"
#include "lib/io.h"
#include "os/appapi.h"
#include "os/os.h"
#include "os/print.h"
#include "os/users.h"
#include "os/watchdog.h"
#include "ui/desktop.h"
#include "ui/desktop_fs.h"
#include "ui/menubar.h"
#include "ui/window.h"

void desktop_refresh_apps_menu(void);

static void present(void) {
    int y0, y1;
    int drawn = wm_compose(&g_menubar, &y0, &y1);
    if (drawn == WM_FRAME_FULL)
        blit();
    else if (drawn == WM_FRAME_PART)
        gpu_blit_rows(y0, y1);
}

static void restart(void) {
    power_anim_run(true);
    cpu_reset();
}

const app_sys_api_t g_app_sys = {
    .size = sizeof(app_sys_api_t),
    .drives = g_drives,
    .drive_paths = g_drive_paths,
    .fs_rev = &g_fs_rev,
    .setup_mode = &g_setup_mode,
    .cfg = &g_cfg,
    .video_mode = &g_video_mode,
    .fdd_formats = FDD_FORMATS,
    .printer_types = PRN_TYPE_NAMES,
    .ata_unit = ata_unit,
    .ata_unit_count = ata_unit_count,
    .ata_place_name = ata_place_name,
    .ata_read_sectors = ata_read_sectors,
    .ata_write_sectors = ata_write_sectors,
    .fs_list_partitions = fs_list_partitions,
    .fs_part_is_fat = fs_part_is_fat,
    .fs_part_type_name = fs_part_type_name,
    .fs_drive_mounted = fs_drive_mounted,
    .fs_mount_drive = fs_mount_drive,
    .fs_unmount = fs_unmount,
    .fs_unmount_unit = fs_unmount_unit,
    .fs_rescan_volumes = fs_rescan_volumes,
    .fs_hd_drive = fs_hd_drive,
    .fs_hd_find = fs_hd_find,
    .fs_hd_where = fs_hd_where,
    .fs_is_hd = fs_is_hd,
    .fs_drive_label = fs_drive_label,
    .fs_get_usage_drive = fs_get_usage_drive,
    .fs_usage_invalidate = fs_usage_invalidate,
    .fs_disk_busy = fs_disk_busy,
    .fs_volume_readonly = fs_volume_readonly,
    .fs_read_sector = fs_read_sector,
    .fs_read_sectors = fs_read_sectors,
    .fs_write_sector = fs_write_sector,
    .fs_find = fs_find,
    .fs_open = fs_open,
    .fs_create = fs_create,
    .fs_read = fs_read,
    .fs_write = fs_write,
    .fs_close = fs_close,
    .fs_delete = fs_delete,
    .fs_resolve_dir = fs_resolve_dir,
    .fat_get = fat_get,
    .fat_set = fat_set,
    .fat_alloc = fat_alloc,
    .fat_free_chain = fat_free_chain,
    .fat_cache_drop = fat_cache_drop,
    .fat_cluster_to_lba = fat_cluster_to_lba,
    .fdd_is_present = fdd_is_present,
    .fdd_drive_kind = fdd_drive_kind,
    .fdd_drive_formats = fdd_drive_formats,
    .fdd_media = fdd_media,
    .fdd_detect = fdd_detect,
    .fdd_total_sectors = fdd_total_sectors,
    .fdd_write_protected = fdd_write_protected,
    .fdd_read_sector = fdd_read_sector,
    .fdd_write_sector = fdd_write_sector,
    .fdd_flush = fdd_flush,
    .fdd_set_media = fdd_set_media,
    .fdd_forget_media = fdd_forget_media,
    .fdd_take_change = fdd_take_change,
    .fdd_format_track = fdd_format_track,
    .fdformat_begin = fdformat_begin,
    .fdformat_step = fdformat_step,
    .inst_change_parts = inst_change_parts,
    .inst_copy_files_parts = inst_copy_files_parts,
    .inst_erase = inst_erase,
    .inst_erase_label = inst_erase_label,
    .inst_format_volume = inst_format_volume,
    .inst_part_installed = inst_part_installed,
    .inst_probe = inst_probe,
    .inst_probe_volume = inst_probe_volume,
    .inst_read_network = inst_read_network,
    .inst_read_parts = inst_read_parts,
    .inst_write_boot_at = inst_write_boot_at,
    .inst_write_network = inst_write_network,
    .inst_write_settings = inst_write_settings,
    .users_name_problem = users_name_problem,
    .users_write_first = users_write_first,
    .video_mode_of = video_mode_of,
    .video_mode_allowed = video_mode_allowed,
    .video_mode_name = video_mode_name,
    .video_mode_reason = video_mode_reason,
    .refresh_apps_menu = desktop_refresh_apps_menu,
    .desktop_fs_set_dirty = desktop_fs_set_dirty,
    .present = present,
    .busy = wd_busy,
    .restart = restart,
};
