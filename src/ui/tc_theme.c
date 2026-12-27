/* SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 */
#include "ui/tc_theme.h"

#include <stddef.h>

void tc_theme_fill_rect_xrgb(uint32_t *fb, int fb_w, int fb_h,
                             int x, int y, int w, int h, uint32_t rgb) {
    int x0 = x < 0 ? 0 : x;
    int y0 = y < 0 ? 0 : y;
    int x1 = x + w > fb_w ? fb_w : x + w;
    int y1 = y + h > fb_h ? fb_h : y + h;
    int py, px;
    uint32_t col = 0xFF000000u | (rgb & 0x00FFFFFFu);

    if (fb == NULL || fb_w <= 0 || fb_h <= 0 || x0 >= x1 || y0 >= y1) {
        return;
    }
    for (py = y0; py < y1; py++) {
        uint32_t *row = fb + (size_t)py * (size_t)fb_w;
        for (px = x0; px < x1; px++) {
            row[px] = col;
        }
    }
}

void tc_theme_fill_vgrad_xrgb(uint32_t *fb, int fb_w, int fb_h,
                              int x, int y, int w, int h,
                              uint32_t top_rgb, uint32_t bot_rgb) {
    int py, px;
    int r0 = (int)((top_rgb >> 16) & 0xFFu);
    int g0 = (int)((top_rgb >> 8) & 0xFFu);
    int b0 = (int)(top_rgb & 0xFFu);
    int r1 = (int)((bot_rgb >> 16) & 0xFFu);
    int g1 = (int)((bot_rgb >> 8) & 0xFFu);
    int b1 = (int)(bot_rgb & 0xFFu);
    int denom = (h > 1) ? (h - 1) : 1;

    if (fb == NULL || fb_w <= 0 || fb_h <= 0 || w <= 0 || h <= 0) {
        return;
    }
    for (py = 0; py < h; py++) {
        int dst_y = y + py;
        int r, g, b;
        uint32_t col;
        uint32_t *row;
        if (dst_y < 0 || dst_y >= fb_h) continue;
        r = r0 + ((r1 - r0) * py) / denom;
        g = g0 + ((g1 - g0) * py) / denom;
        b = b0 + ((b1 - b0) * py) / denom;
        col = 0xFF000000u | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
        row = fb + (size_t)dst_y * (size_t)fb_w;
        for (px = 0; px < w; px++) {
            int dst_x = x + px;
            if (dst_x >= 0 && dst_x < fb_w) {
                row[dst_x] = col;
            }
        }
    }
}

void tc_theme_draw_bevel_xrgb(uint32_t *fb, int fb_w, int fb_h,
                              int x, int y, int w, int h,
                              uint32_t fill_rgb, int pressed) {
    uint32_t tl = pressed ? TC_COL_BEVEL_DARK : TC_COL_BEVEL_LIGHT;
    uint32_t br = pressed ? TC_COL_BEVEL_LIGHT : TC_COL_BEVEL_DARK;

    if (fb == NULL || w <= 0 || h <= 0) return;
    tc_theme_fill_rect_xrgb(fb, fb_w, fb_h, x, y, w, h, fill_rgb);
    /* Top & left */
    tc_theme_fill_rect_xrgb(fb, fb_w, fb_h, x, y, w, TC_BEVEL_PX, tl);
    tc_theme_fill_rect_xrgb(fb, fb_w, fb_h, x, y, TC_BEVEL_PX, h, tl);
    /* Bottom & right */
    tc_theme_fill_rect_xrgb(fb, fb_w, fb_h, x, y + h - TC_BEVEL_PX, w, TC_BEVEL_PX, br);
    tc_theme_fill_rect_xrgb(fb, fb_w, fb_h, x + w - TC_BEVEL_PX, y, TC_BEVEL_PX, h, br);
}
