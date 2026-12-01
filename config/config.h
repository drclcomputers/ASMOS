// Copyright (c) 2026 @drclcomputers. All rights reserved.
//
// This work is licensed under the terms of the MIT license.
// For a copy, see <https://opensource.org/licenses/MIT>.

#ifndef CONFIG_H
#define CONFIG_H

#define VER "4.1.4"

extern int g_screen_width;
extern int g_screen_height;
extern int g_backbuf_size;
extern int g_video_mode;
#define SCREEN_WIDTH g_screen_width
#define SCREEN_HEIGHT g_screen_height
#define RESMODE g_video_mode

#define TARGET_FPS 60
#define FRAME_TIME_MS (1000 / TARGET_FPS)
#define WIN_ANIM_DEFAULT_FRAMES (TARGET_FPS / 3)

/* the back buffer: after the kernel's zeroed data, above 1 MB (linker.ld) */
extern unsigned char _backbuf[];
/* RAM in bytes as the BIOS reported it at boot (INT 15h AH=88h), 0 =
 * unknown; set in kernel.c */
extern unsigned int g_ram_bytes;
#define BACKBUF ((uint8_t *)_backbuf)
#define BACKBUF_SIZE g_backbuf_size
#define HEAP_MIN_START (0x100000)
#define HEAP_END_MAX 0x4000000

#define BLACK 0
#define BLUE 1
#define GREEN 2
#define CYAN 3
#define RED 4
#define MAGENTA 5
#define BROWN 6
#define LIGHT_GRAY 7
#define DARK_GRAY 8
#define LIGHT_BLUE 9
#define LIGHT_GREEN 10
#define LIGHT_CYAN 11
#define LIGHT_RED 12
#define LIGHT_MAGENTA 13
#define YELLOW 14
#define WHITE 15

#define WALLPAPER_SOLID 0
#define WALLPAPER_CHECKERBOARD 1
#define WALLPAPER_STRIPES 2
#define WALLPAPER_VERTICAL_STRIPES 3
#define WALLPAPER_DOTS 4
#define WALLPAPER_CUSTOM 5  /* g_cfg.wall_custom, 8x8 */
#define WALLPAPER_PICTURE 6 /* g_cfg.wall_picture: BMP, JPEG or GIF */

/* how the picture covers the screen (g_cfg.wall_fit) */
#define WALL_FIT_CENTER 0
#define WALL_FIT_TILE 1
#define WALL_FIT_STRETCH 2

#define MENUBAR_H 10
#define TASKBAR_H 10

#endif
