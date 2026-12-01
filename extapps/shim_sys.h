// Copyright (c) 2026 @drclcomputers. All rights reserved.
//
// This work is licensed under the terms of the MIT license.
// For a copy, see <https://opensource.org/licenses/MIT>.

#ifndef EXTAPPS_SHIM_SYS_H
#define EXTAPPS_SHIM_SYS_H

/* For the system tools (bundled apps): the kernel's disk, volume, floppy
 * and install functions under their own names (extapps/shim_sys.c), and
 * its variables, through os/appapi.h's app_sys_api_t */

#include "extapps/shim.h"

#include "config/config.h"
#include "config/runtime_config.h"
#include "config/video_cfg.h"
#include "drivers/ata.h"
#include "drivers/fdd.h"
#include "fs/fat_io.h"
#include "fs/fdformat.h"
#include "fs/fs.h"
#include "fs/install.h"
#include "os/print.h"
#include "os/users.h"

#define g_drives (A->sys->drives)
#define g_drive_paths (A->sys->drive_paths)
#define g_fs_rev (*A->sys->fs_rev)
#define g_setup_mode (*A->sys->setup_mode)
#define g_cfg (*A->sys->cfg)
#define g_video_mode (*A->sys->video_mode)
#define FDD_FORMATS (A->sys->fdd_formats)
#define PRN_TYPE_NAMES (A->sys->printer_types)

void desktop_refresh_apps_menu(void);
void desktop_fs_set_dirty(void);
void sys_present(void); /* the screen drawn now */
void wd_busy(void);
void sys_restart(void); /* the restart animation */

#endif
