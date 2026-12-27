/* SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 */
#ifndef TC_UI_H
#define TC_UI_H

/*
 * tpd (Thought Police Department) LVGL 9.x + SDL2 renderer and event loop.
 *
 * - Window titled "Thoughtcrime".
 * - Custom 1 px two-tone bevels (Jet Blue dark NeXTSTEP palette).
 * - Virtualized track list: renders into a fixed pool of rows (never one
 *   LVGL object per track).
 * - Supports desktop, 640x480 handheld, and 480x320 compact layouts.
 * - Headless --screenshot <file.bmp> mode renders straight to a BMP file
 *   without requiring a physical GPU or display.
 */

#include "common/tc_library.h"
#include "ui/tc_client.h"
#include "ui/tc_model.h"

typedef struct tc_ui_opts {
    int width;
    int height;
    const char *socket_path;
    const char *library_path;
    const char *screenshot_path;
    int headless;
} tc_ui_opts;

/* Renders a full Thoughtcrime frame to an XRGB8888 pixel buffer. */
void tc_ui_render_software(const tc_ui_model *m, const tc_library *lib,
                           const char *now_playing, uint32_t *fb,
                           int fb_w, int fb_h);

/* Saves an XRGB8888 pixel buffer as an uncompressed 24-bit BMP. */
tc_status tc_ui_save_bmp(const char *path, const uint32_t *fb, int w, int h);

/* Runs the tpd window (or captures a screenshot and exits if requested). */
int tc_ui_run(const tc_ui_opts *opts);

#endif /* TC_UI_H */
