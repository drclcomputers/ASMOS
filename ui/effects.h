// Copyright (c) 2026 @drclcomputers. All rights reserved.
//
// This work is licensed under the terms of the MIT license.
// For a copy, see <https://opensource.org/licenses/MIT>.

#ifndef UI_EFFECTS_H
#define UI_EFFECTS_H

#include "lib/core.h"

bool fx_on(void);

void fx_dissolve(int level, uint8_t (*target)(int x, int y));

void fx_zoom(int x, int y, int w, int h, int step, int steps, uint8_t col);

void fx_power_off(void);

void fx_dots(int cx, int y, int n, uint8_t on, uint8_t off);

#endif
