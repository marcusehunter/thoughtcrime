/* SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 */
#ifndef TC_THEME_H
#define TC_THEME_H

/*
 * Single theme definition for Thoughtcrime (tpd).
 * Jet Blue dark NeXTSTEP feel from docs/SPEC.md: square, dense, calm,
 * 1 px two-tone bevels (light top/left, shadow bottom/right, swapped pressed).
 */

#include <stdint.h>

/* 0xRRGGBB color palette */
#define TC_COL_WINDOW      0x15181Eu
#define TC_COL_PANEL       0x222731u
#define TC_COL_CONTROL     0x2B313Du
#define TC_COL_BEVEL_LIGHT 0x4B5567u
#define TC_COL_BEVEL_DARK  0x07090Cu
#define TC_COL_TEXT        0xDDE3EEu
#define TC_COL_TEXT_MUTED  0x8A94A6u
#define TC_COL_SEL_START   0x2F66C8u
#define TC_COL_SEL_END     0x1B3F86u

#define TC_BEVEL_PX 1

/* Software framebuffer 1 px two-tone bevel drawer (ARGB8888 / XRGB8888). */
void tc_theme_draw_bevel_xrgb(uint32_t *fb, int fb_w, int fb_h,
                              int x, int y, int w, int h,
                              uint32_t fill_rgb, int pressed);

/* Fill a rectangle with a solid 0xRRGGBB color in XRGB8888 framebuffer. */
void tc_theme_fill_rect_xrgb(uint32_t *fb, int fb_w, int fb_h,
                             int x, int y, int w, int h, uint32_t rgb);

/* Fill a rectangle with a vertical gradient (top_rgb -> bot_rgb). */
void tc_theme_fill_vgrad_xrgb(uint32_t *fb, int fb_w, int fb_h,
                              int x, int y, int w, int h,
                              uint32_t top_rgb, uint32_t bot_rgb);

#endif /* TC_THEME_H */
