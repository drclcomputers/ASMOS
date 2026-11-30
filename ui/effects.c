// Copyright (c) 2026 @drclcomputers. All rights reserved.
//
// This work is licensed under the terms of the MIT license.
// For a copy, see <https://opensource.org/licenses/MIT>.

#include "ui/effects.h"

#include "config/config.h"
#include "config/runtime_config.h"
#include "drivers/gpu.h"
#include "lib/graphics.h"
#include "lib/time.h"

bool fx_on(void) { return !g_cfg.reduce_motion; }

static const uint8_t BAYER[4][4] = {
    {0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};

void fx_dissolve(int level, uint8_t (*target)(int x, int y)) {
    uint8_t *bb = BACKBUF;
    for (int y = 0; y < SCREEN_HEIGHT; y++) {
        uint8_t *row = bb + y * SCREEN_WIDTH;
        const uint8_t *b = BAYER[y & 3];
        for (int x = 0; x < SCREEN_WIDTH; x++)
            if (b[x & 3] < level)
                row[x] = target ? target(x, y) : BLACK;
    }
}

void fx_zoom(int x, int y, int w, int h, int step, int steps, uint8_t col) {
    if (steps < 1 || step < 1)
        return;
    if (step > steps)
        step = steps;
    int cx = x + w / 2, cy = y + h / 2;
    for (int k = step > 2 ? step - 2 : 1; k <= step; k++) { /* a trail */
        int rw = w * k / steps, rh = h * k / steps;
        if (rw < 2 || rh < 2)
            continue;
        draw_rect(cx - rw / 2, cy - rh / 2, rw, rh, col);
    }
}

void fx_dots(int cx, int y, int n, uint8_t on, uint8_t off) {
    for (int i = 0; i < 5; i++)
        fill_rect(cx - 22 + i * 10, y, 4, 4, i < n ? on : off);
}

void fx_power_off(void) {
    int cy = SCREEN_HEIGHT / 2, h = SCREEN_HEIGHT;

    for (int s = 0; s < 8; s++) {
        h = h * 3 / 5;
        if (h < 2)
            h = 2;
        clear_screen(BLACK);
        fill_rect(0, cy - h / 2, SCREEN_WIDTH, h, s < 3 ? DARK_GRAY : WHITE);
        gpu_invalidate();
        blit();
        sleep_ms(30);
    }

    for (int w = SCREEN_WIDTH; w > 4; w = w * 2 / 3) {
        clear_screen(BLACK);
        fill_rect((SCREEN_WIDTH - w) / 2, cy - 1, w, 2, WHITE);
        gpu_invalidate();
        blit();
        sleep_ms(25);
    }
    static const uint8_t FADE[3] = {WHITE, LIGHT_GRAY, DARK_GRAY};
    for (int i = 0; i < 3; i++) {
        clear_screen(BLACK);
        fill_rect(SCREEN_WIDTH / 2 - 1, cy - 1, 3, 3, FADE[i]);
        gpu_invalidate();
        blit();
        sleep_ms(80);
    }
    clear_screen(BLACK);
    gpu_invalidate();
    blit();
}
