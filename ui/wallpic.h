// Copyright (c) 2026 @drclcomputers. All rights reserved.
//
// This work is licensed under the terms of the MIT license.
// For a copy, see <https://opensource.org/licenses/MIT>.

#ifndef UI_WALLPIC_H
#define UI_WALLPIC_H

/* The desktop's picture (WALLPAPER_PICTURE): g_cfg.wall_picture, a BMP,
 * JPEG or GIF, centred, tiled or stretched (g_cfg.wall_fit). It is read
 * once, at the size it is shown at, in the screen's colours, and kept
 * (at most a screen's worth of pixels); read again when the path, the fit
 * or the screen changes. Around a centred one: g_cfg's Color A. */

#include "lib/core.h"

const char *wallpic_check(const char *path);
bool wallpic_draw(void);
void wallpic_draw_scaled(int x, int y, int w, int h);
const char *wallpic_set(const char *path);
void wallpic_forget(void);

#endif
