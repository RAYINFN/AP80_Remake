#pragma once
#include "boot-pixels.h"

/* U-Boot and Recovery's canvas use portrait BGRX. The Linux framebuffer
 * scans columns right to left with an opaque high byte. */
static inline void boot_logo(unsigned int *out, int panel)
{
    const unsigned int alpha = panel ? 0xff000000u : 0;
    for (int i = 0; i < 360*480; ++i) out[i] = alpha;
    for (int x = 0; x < LOGO_W; ++x) {
        for (int y = 0; y < LOGO_H; ++y) {
            int u = LOGO_X+x, v = LOGO_Y+y;
            out[panel ? (359-u)*480+v : v*360+u] = alpha | logo_rgb[y][x];
        }
    }
}
