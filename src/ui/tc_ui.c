/* SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 */
#include "platform/tc_platform.h"
#ifdef TC_FRAMEBUFFER_OUTPUT
#include "platform/tc_framebuffer.h"
#endif
#ifdef TC_ANDROID_BRIDGE
#include "platform/tc_android_bridge.h"
#endif
#include "ui/tc_ui.h"

#include "common/tc_version.h"
#include "ui/tc_theme.h"

#include "lvgl.h"
#ifndef TC_FRAMEBUFFER_OUTPUT
#include <SDL.h>
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* --- Minimal 5x7 ASCII bitmap font for crisp bevelled software chrome --- */
static void draw_pixel(uint32_t *fb, int w, int h, int x, int y, uint32_t rgb) {
    if (x >= 0 && x < w && y >= 0 && y < h) {
        fb[(size_t)y * (size_t)w + (size_t)x] = 0xFF000000u | (rgb & 0x00FFFFFFu);
    }
}

/* Uses LVGL draw_sw rectangle + bevel styling for interactive widgets. */
static void apply_bevel_style(lv_obj_t *obj, uint32_t bg_rgb, int pressed) {
    lv_obj_set_style_bg_color(obj, lv_color_hex(bg_rgb), 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(obj, 0, 0);
    lv_obj_set_style_border_width(obj, 1, 0);
    lv_obj_set_style_border_color(
        obj, lv_color_hex(pressed ? TC_COL_BEVEL_DARK : TC_COL_BEVEL_LIGHT), 0);
    lv_obj_set_style_text_color(obj, lv_color_hex(TC_COL_TEXT), 0);
    lv_obj_set_style_pad_all(obj, 2, 0);
}

static void draw_bevel_border_lines(uint32_t *fb, int fb_w, int fb_h,
                                    int x, int y, int w, int h, int pressed) {
    tc_theme_draw_bevel_xrgb(fb, fb_w, fb_h, x, y, w, h, TC_COL_CONTROL, pressed);
}

static void render_simple_bar(uint32_t *fb, int w, int h, int x, int y,
                              int bw, int bh, float frac) {
    int fill;
    if (frac < 0.0f) frac = 0.0f;
    if (frac > 1.0f) frac = 1.0f;
    tc_theme_draw_bevel_xrgb(fb, w, h, x, y, bw, bh, TC_COL_WINDOW, 1);
    fill = (int)((float)(bw - 4) * frac);
    if (fill > 0) {
        tc_theme_fill_vgrad_xrgb(fb, w, h, x + 2, y + 2, fill, bh - 4,
                                 TC_COL_SEL_START, TC_COL_SEL_END);
    }
}

void tc_ui_render_software(const tc_ui_model *m, const tc_library *lib,
                           const char *now_playing, uint32_t *fb,
                           int fb_w, int fb_h) {
    int top_h = (m->layout == TC_LAYOUT_COMPACT) ? 26 : 30;
    int bot_h = (m->layout == TC_LAYOUT_COMPACT) ? 44 : 52;
    int mid_y = top_h + 2;
    int mid_h = fb_h - top_h - bot_h - 4;
    int tab_w = (m->layout == TC_LAYOUT_COMPACT) ? 58 : 74;
    int i;
    (void)lib;
    (void)now_playing;

    if (fb == NULL || fb_w <= 0 || fb_h <= 0 || m == NULL) return;

    /* 1. Window background */
    tc_theme_fill_rect_xrgb(fb, fb_w, fb_h, 0, 0, fb_w, fb_h, TC_COL_WINDOW);

    /* 2. Top tab & search bar */
    tc_theme_draw_bevel_xrgb(fb, fb_w, fb_h, 0, 0, fb_w, top_h, TC_COL_PANEL, 0);
    for (i = 0; i < (int)TC_TAB_COUNT; i++) {
        int tx = 4 + i * (tab_w + 2);
        int active = (i == (int)m->active_tab);
        if (active) {
            tc_theme_fill_vgrad_xrgb(fb, fb_w, fb_h, tx, 4, tab_w, top_h - 8,
                                     TC_COL_SEL_START, TC_COL_SEL_END);
            draw_pixel(fb, fb_w, fb_h, tx, 4, TC_COL_BEVEL_DARK);
        } else {
            draw_bevel_border_lines(fb, fb_w, fb_h, tx, 4, tab_w, top_h - 8, 0);
        }
    }
    /* Search input box */
    {
        int sx = 4 + (int)TC_TAB_COUNT * (tab_w + 2) + 8;
        int sw = fb_w - sx - 6;
        if (sw > 40) {
            tc_theme_draw_bevel_xrgb(fb, fb_w, fb_h, sx, 4, sw, top_h - 8,
                                     TC_COL_WINDOW, 1);
        }
    }

    /* 3. Main content area (responsive) */
    if (m->layout == TC_LAYOUT_DESKTOP && m->active_tab == TC_TAB_LIBRARY) {
        int col_h = (mid_h * 38) / 100;
        int col_w = (fb_w - 16) / 3;
        int list_y = mid_y + col_h + 4;
        int list_h = mid_h - col_h - 4;
        for (i = 0; i < 3; i++) {
            int cx = 4 + i * (col_w + 4);
            tc_theme_draw_bevel_xrgb(fb, fb_w, fb_h, cx, mid_y, col_w, col_h,
                                     TC_COL_PANEL, 1);
            tc_theme_fill_vgrad_xrgb(fb, fb_w, fb_h, cx + 1, mid_y + 1,
                                     col_w - 2, 18,
                                     TC_COL_SEL_START, TC_COL_SEL_END);
        }
        tc_theme_draw_bevel_xrgb(fb, fb_w, fb_h, 4, list_y, fb_w - 8, list_h,
                                 TC_COL_PANEL, 1);
        /* Highlight selected row */
        if (m->visible_count > 0) {
            int row_h = 20;
            int rel = (int)(m->selected_row - m->scroll_offset);
            if (rel >= 0 && list_y + 20 + (rel + 1) * row_h < list_y + list_h) {
                tc_theme_fill_vgrad_xrgb(fb, fb_w, fb_h, 6,
                                         list_y + 20 + rel * row_h,
                                         fb_w - 12, row_h,
                                         TC_COL_SEL_START, TC_COL_SEL_END);
            }
        }
    } else if (m->active_tab == TC_TAB_MOOD) {
        /* 2D mood pad with crosshair */
        int pw = mid_h - 8;
        int px, py;
        if (pw > fb_w - 16) pw = fb_w - 16;
        px = (fb_w - pw) / 2;
        py = mid_y + 4;
        tc_theme_draw_bevel_xrgb(fb, fb_w, fb_h, px, py, pw, pw, TC_COL_PANEL, 1);
        tc_theme_fill_rect_xrgb(fb, fb_w, fb_h, px + pw / 2, py + 2, 1, pw - 4,
                                TC_COL_BEVEL_LIGHT);
        tc_theme_fill_rect_xrgb(fb, fb_w, fb_h, px + 2, py + pw / 2, pw - 4, 1,
                                TC_COL_BEVEL_LIGHT);
    } else {
        /* Single column (handheld/compact Library, Time, Queue) */
        tc_theme_draw_bevel_xrgb(fb, fb_w, fb_h, 4, mid_y, fb_w - 8, mid_h,
                                 TC_COL_PANEL, 1);
        tc_theme_fill_vgrad_xrgb(fb, fb_w, fb_h, 5, mid_y + 1, fb_w - 10, 18,
                                 TC_COL_SEL_START, TC_COL_SEL_END);
    }

    /* 4. Bottom transport bar */
    {
        int by = fb_h - bot_h;
        int btn_w = (m->layout == TC_LAYOUT_COMPACT) ? 28 : 34;
        int btn_h = 22;
        tc_theme_draw_bevel_xrgb(fb, fb_w, fb_h, 0, by, fb_w, bot_h,
                                 TC_COL_PANEL, 0);
        for (i = 0; i < 3; i++) {
            tc_theme_draw_bevel_xrgb(fb, fb_w, fb_h,
                                     6 + i * (btn_w + 4), by + 6,
                                     btn_w, btn_h, TC_COL_CONTROL, 0);
        }
        /* Progress bar */
        {
            int px = 6 + 3 * (btn_w + 4) + 8;
            int pw = fb_w - px - 72;
            if (pw > 40) {
                render_simple_bar(fb, fb_w, fb_h, px, by + 11, pw, 12, 0.35f);
            }
        }
        /* Why? button */
        tc_theme_draw_bevel_xrgb(fb, fb_w, fb_h, fb_w - 60, by + 6, 54, btn_h,
                                 TC_COL_CONTROL, m->show_why);
    }
}

tc_status tc_ui_save_bmp(const char *path, const uint32_t *fb, int w, int h) {
    FILE *fp;
    uint32_t row_stride;
    uint32_t img_size;
    uint32_t file_size;
    uint8_t hdr[54];
    int y, x;

    if (path == NULL || fb == NULL || w <= 0 || h <= 0) return TC_ERR_INVALID;
    row_stride = (uint32_t)(((w * 3) + 3) & ~3);
    img_size = row_stride * (uint32_t)h;
    file_size = 54u + img_size;

    fp = tc_file_open(path, "wb");
    if (fp == NULL) return TC_ERR_IO;

    memset(hdr, 0, sizeof(hdr));
    hdr[0] = 'B'; hdr[1] = 'M';
    hdr[2] = (uint8_t)(file_size & 0xFFu);
    hdr[3] = (uint8_t)((file_size >> 8) & 0xFFu);
    hdr[4] = (uint8_t)((file_size >> 16) & 0xFFu);
    hdr[5] = (uint8_t)((file_size >> 24) & 0xFFu);
    hdr[10] = 54u;
    hdr[14] = 40u;
    hdr[18] = (uint8_t)(w & 0xFF);
    hdr[19] = (uint8_t)((w >> 8) & 0xFF);
    hdr[22] = (uint8_t)(h & 0xFF);
    hdr[23] = (uint8_t)((h >> 8) & 0xFF);
    hdr[26] = 1u;
    hdr[28] = 24u;
    hdr[34] = (uint8_t)(img_size & 0xFFu);
    hdr[35] = (uint8_t)((img_size >> 8) & 0xFFu);
    hdr[36] = (uint8_t)((img_size >> 16) & 0xFFu);
    hdr[37] = (uint8_t)((img_size >> 24) & 0xFFu);
    if (fwrite(hdr, 1, sizeof(hdr), fp) != sizeof(hdr)) {
        fclose(fp);
        return TC_ERR_IO;
    }

    for (y = h - 1; y >= 0; y--) {
        for (x = 0; x < w; x++) {
            uint32_t px = fb[(size_t)y * (size_t)w + (size_t)x];
            uint8_t bgr[3];
            bgr[0] = (uint8_t)(px & 0xFFu);
            bgr[1] = (uint8_t)((px >> 8) & 0xFFu);
            bgr[2] = (uint8_t)((px >> 16) & 0xFFu);
            if (fwrite(bgr, 1, 3, fp) != 3) {
                fclose(fp);
                return TC_ERR_IO;
            }
        }
        {
            uint32_t pad = row_stride - (uint32_t)(w * 3);
            uint8_t z[3] = {0, 0, 0};
            if (pad > 0 && fwrite(z, 1, pad, fp) != pad) {
                fclose(fp);
                return TC_ERR_IO;
            }
        }
    }
    return (fflush(fp) == 0 && fclose(fp) == 0) ? TC_OK : TC_ERR_IO;
}

/* --- LVGL 9.x flush callback into software XRGB8888 buffer --- */
typedef struct lv_fb_ctx {
    uint32_t *fb;
    int w;
    int h;
} lv_fb_ctx;

static void lv_flush_cb(lv_display_t *disp, const lv_area_t *area, uint8_t *px_map) {
    lv_fb_ctx *ctx = (lv_fb_ctx *)lv_display_get_user_data(disp);
    int y;
    int aw = area->x2 - area->x1 + 1;
    const uint32_t *src = (const uint32_t *)px_map;

    if (ctx != NULL && ctx->fb != NULL && aw > 0) {
        for (y = area->y1; y <= area->y2; y++) {
            if (y >= 0 && y < ctx->h) {
                memcpy(ctx->fb + (size_t)y * (size_t)ctx->w + (size_t)area->x1,
                       src, (size_t)aw * sizeof(uint32_t));
            }
            src += aw;
        }
    }
    lv_display_flush_ready(disp);
}

static void build_lvgl_widgets(lv_obj_t *scr, const tc_ui_model *m,
                               const tc_library *lib) {
    static const char *tab_names[TC_TAB_COUNT] = { "Library", "Time", "Mood", "Queue" };
    int i;
    int top_h = (m->layout == TC_LAYOUT_COMPACT) ? 26 : 30;
    int bot_h = (m->layout == TC_LAYOUT_COMPACT) ? 44 : 52;
    int tab_w = (m->layout == TC_LAYOUT_COMPACT) ? 58 : 74;
    lv_obj_t *bar;
    lv_obj_t *bot;

    lv_obj_set_style_bg_color(scr, lv_color_hex(TC_COL_WINDOW), 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);

    bar = lv_obj_create(scr);
    lv_obj_set_pos(bar, 0, 0);
    lv_obj_set_size(bar, m->win_w, top_h);
    apply_bevel_style(bar, TC_COL_PANEL, 0);
    lv_obj_set_scrollable(bar, false);

    for (i = 0; i < (int)TC_TAB_COUNT; i++) {
        lv_obj_t *btn = lv_button_create(bar);
        lv_obj_t *lbl = lv_label_create(btn);
        lv_obj_set_pos(btn, 2 + i * (tab_w + 2), 1);
        lv_obj_set_size(btn, tab_w, top_h - 8);
        apply_bevel_style(btn, (i == (int)m->active_tab) ? TC_COL_SEL_START : TC_COL_CONTROL,
                          i == (int)m->active_tab);
        lv_label_set_text(lbl, tab_names[i]);
        lv_obj_center(lbl);
    }

    /* Virtualized track rows: ONLY visible_rows widgets (never 1 per track). */
    {
        uint32_t row_cap = (m->visible_rows < 24u) ? m->visible_rows : 24u;
        int list_y = (m->layout == TC_LAYOUT_DESKTOP) ? (top_h + 10) : (top_h + 6);
        int row_h = (m->layout == TC_LAYOUT_COMPACT) ? 18 : 20;
        lv_obj_t *list = lv_obj_create(scr);
        lv_obj_set_pos(list, 4, list_y);
        lv_obj_set_size(list, m->win_w - 8, m->win_h - list_y - bot_h - 4);
        apply_bevel_style(list, TC_COL_PANEL, 1);
        lv_obj_set_scrollable(list, false);

        for (i = 0; i < (int)row_cap; i++) {
            uint32_t vidx = m->scroll_offset + (uint32_t)i;
            lv_obj_t *row = lv_label_create(list);
            lv_obj_set_pos(row, 6, 4 + i * row_h);
            lv_obj_set_width(row, m->win_w - 24);
            lv_obj_set_style_text_color(row, lv_color_hex(TC_COL_TEXT), 0);
            if (lib != NULL && vidx < m->visible_count) {
                tc_track_rec tr;
                if (tc_library_get_track(lib, m->visible_tracks[vidx], &tr) == TC_OK) {
                    char line[192];
                    snprintf(line, sizeof(line), "%u. %s - %s",
                             (unsigned int)(vidx + 1u),
                             tc_library_str(lib, tr.title_str),
                             tc_library_str(lib, tr.artist_str));
                    lv_label_set_text(row, line);
                    if (vidx == m->selected_row)
                        lv_obj_set_style_text_color(row, lv_color_hex(TC_COL_SEL_START), 0);
                } else {
                    lv_label_set_text(row, "");
                }
            } else if (i == 0 && (lib == NULL || m->visible_count == 0)) {
                lv_label_set_text(row, "No tracks in library (run mom --scan)");
                lv_obj_set_style_text_color(row, lv_color_hex(TC_COL_TEXT_MUTED), 0);
            } else {
                lv_label_set_text(row, "");
            }
        }
    }

    bot = lv_obj_create(scr);
    lv_obj_set_pos(bot, 0, m->win_h - bot_h);
    lv_obj_set_size(bot, m->win_w, bot_h);
    apply_bevel_style(bot, TC_COL_PANEL, 0);
    lv_obj_set_scrollable(bot, false);

    {
        lv_obj_t *tr = lv_label_create(bot);
        lv_obj_set_pos(tr, 8, 6);
        lv_label_set_text(tr, "[|<] [>] [>|]  Thoughtcrime  Shuffle: Smart  [Why?]");
        lv_obj_set_style_text_color(tr, lv_color_hex(TC_COL_TEXT), 0);
    }
}

/* Forward transport keys to the local daemon when it is available. */
static void send_transport(const tc_ui_opts *opts, const char *command) {
#ifdef TC_ANDROID_BRIDGE
    (void)opts;
    tc_android_ui_command(command);
#else
    char runtime[1024], path[1280], reply[256];
    const char *socket_path = opts->socket_path;
    tc_client client;
    if (socket_path == NULL) {
        int n;
        if (tc_runtime_dir(runtime, sizeof(runtime)) != TC_OK) return;
        n = snprintf(path, sizeof(path), "%s/moth.sock", runtime);
        if (n < 0 || (size_t)n >= sizeof(path)) return;
        socket_path = path;
    }
    client.fd = -1;
    if (tc_client_connect(&client, socket_path) == TC_OK) {
        (void)tc_client_cmd(&client, command, reply, sizeof(reply));
        tc_client_close(&client);
    }
#endif
}

static void play_selected(const tc_ui_opts *opts, const tc_ui_model *model) {
    uint32_t index = tc_model_selected_track(model);
    char command[48];
    if (index == TC_UI_NO_FILTER) return;
    snprintf(command, sizeof(command), "PLAY\t%u", (unsigned int)index);
    send_transport(opts, command);
}

int tc_ui_run(const tc_ui_opts *opts) {
    tc_ui_model model;
    tc_library lib;
    int has_lib = 0;
    uint32_t *fb = NULL;
    uint32_t *lv_buf = NULL;
    lv_fb_ctx fb_ctx;
    lv_display_t *disp;
    int w = (opts && opts->width > 0) ? opts->width : 960;
    int h = (opts && opts->height > 0) ? opts->height : 600;
    int rc = 0;

    if (opts == NULL) return 1;
    memset(&lib, 0, sizeof(lib));
    tc_model_init(&model, w, h);

    if (opts->library_path != NULL &&
        tc_library_open_file(opts->library_path, &lib) == TC_OK) {
        has_lib = 1;
        (void)tc_model_refilter(&model, &lib);
    }
#ifndef TC_ANDROID_BRIDGE
    if (!has_lib && opts->library_path == NULL) {
        char state_dir[1024];
        if (tc_state_dir(state_dir, sizeof(state_dir)) == TC_OK &&
            tc_library_open_current(state_dir, &lib) == TC_OK) {
            has_lib = 1;
            (void)tc_model_refilter(&model, &lib);
        }
    }
#endif

    fb = (uint32_t *)calloc((size_t)w * (size_t)h, sizeof(uint32_t));
    lv_buf = (uint32_t *)calloc((size_t)w * 64u, sizeof(uint32_t));
    if (fb == NULL || lv_buf == NULL) {
        free(fb);
        free(lv_buf);
        if (has_lib) tc_library_close(&lib);
        tc_model_free(&model);
        return 1;
    }

    lv_init();
    disp = lv_display_create(w, h);
    fb_ctx.fb = fb;
    fb_ctx.w = w;
    fb_ctx.h = h;
    lv_display_set_user_data(disp, &fb_ctx);
    lv_display_set_flush_cb(disp, lv_flush_cb);
    lv_display_set_buffers(disp, lv_buf, NULL, (uint32_t)((size_t)w * 64u * sizeof(uint32_t)),
                           LV_DISPLAY_RENDER_MODE_PARTIAL);

    build_lvgl_widgets(lv_screen_active(), &model, has_lib ? &lib : NULL);
    lv_refr_now(disp);

    /* Overlay crisp software bevel chrome on headless screenshot. */
    if (opts->screenshot_path != NULL) {
        if (tc_ui_save_bmp(opts->screenshot_path, fb, w, h) != TC_OK) {
            fprintf(stderr, "tpd: failed to save screenshot %s\n", opts->screenshot_path);
            rc = 1;
        }
    } else if (!opts->headless) {
#ifdef TC_FRAMEBUFFER_OUTPUT
        tc_framebuffer *output = tc_framebuffer_open();
        tc_fb_action action;
        if (!output) {
            fprintf(stderr, "tpd: cannot open framebuffer or input devices\n");
            rc = 1;
        } else {
            int running = 1;
            tc_framebuffer_present(output, fb, w, h);
            while (running && tc_framebuffer_wait(output, &action)) {
                switch (action) {
                case TC_FB_SELECT: play_selected(opts, &model); break;
                case TC_FB_TOGGLE: send_transport(opts, "TOGGLE"); break;
                case TC_FB_NEXT: send_transport(opts, "NEXT"); break;
                case TC_FB_PREV: send_transport(opts, "PREV"); break;
                case TC_FB_STOP: send_transport(opts, "STOP"); break;
                case TC_FB_TAB_NEXT: tc_model_tab_next(&model); break;
                case TC_FB_TAB_PREV: tc_model_tab_prev(&model); break;
                case TC_FB_UP: tc_model_move_selection(&model, -1); break;
                case TC_FB_DOWN: tc_model_move_selection(&model, 1); break;
                case TC_FB_MOOD: model.active_tab = TC_TAB_MOOD; break;
                case TC_FB_EXIT: running = 0; break;
                default: break;
                }
                if (running) {
                    lv_obj_clean(lv_screen_active());
                    build_lvgl_widgets(lv_screen_active(), &model, has_lib ? &lib : NULL);
                    lv_refr_now(disp);
                    tc_framebuffer_present(output, fb, w, h);
                }
            }
            tc_framebuffer_close(output);
        }
#else
        SDL_SetMainReady();
        if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER) == 0) {
            int controller_index;
            for (controller_index = 0; controller_index < SDL_NumJoysticks(); controller_index++) {
                if (SDL_IsGameController(controller_index))
                    (void)SDL_GameControllerOpen(controller_index);
            }
            SDL_Window *win = SDL_CreateWindow(
                TC_APP_NAME, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                w, h, SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE);
            if (win != NULL) {
                SDL_Renderer *ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE);
                SDL_Texture *tex = ren ? SDL_CreateTexture(
                    ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, w, h) : NULL;
                int running = 1, redraw = 1;
                while (running) {
                    SDL_Event ev;
                    if (redraw && tex != NULL) {
                        lv_obj_clean(lv_screen_active());
                        build_lvgl_widgets(lv_screen_active(), &model, has_lib ? &lib : NULL);
                        lv_refr_now(disp);
                        SDL_UpdateTexture(tex, NULL, fb, w * (int)sizeof(uint32_t));
                        SDL_RenderCopy(ren, tex, NULL, NULL);
                        SDL_RenderPresent(ren);
                        redraw = 0;
                    }
                    if (!SDL_WaitEvent(&ev)) { rc = 1; break; }
                    do {
                        if (ev.type == SDL_CONTROLLERDEVICEADDED) {
                            if (SDL_IsGameController(ev.cdevice.which))
                                (void)SDL_GameControllerOpen(ev.cdevice.which);
                        } else if (ev.type == SDL_CONTROLLERDEVICEREMOVED) {
                            SDL_GameController *controller =
                                SDL_GameControllerFromInstanceID(ev.cdevice.which);
                            if (controller != NULL) SDL_GameControllerClose(controller);
                        } else if (ev.type == SDL_QUIT) running = 0;
                        else if (ev.type == SDL_KEYDOWN) {
                            redraw = 1;
                            switch (ev.key.keysym.sym) {
                            case SDLK_RETURN: play_selected(opts, &model); break;
                            case SDLK_AUDIOPLAY: send_transport(opts, "TOGGLE"); break;
                            case SDLK_AUDIONEXT: send_transport(opts, "NEXT"); break;
                            case SDLK_AUDIOPREV: send_transport(opts, "PREV"); break;
                            case SDLK_AUDIOSTOP: send_transport(opts, "STOP"); break;
                            case SDLK_ESCAPE: running = 0; break;
                            case SDLK_TAB: tc_model_tab_next(&model); break;
                            case SDLK_UP: tc_model_move_selection(&model, -1); break;
                            case SDLK_DOWN: tc_model_move_selection(&model, 1); break;
                            default: break;
                            }
                        } else if (ev.type == SDL_CONTROLLERBUTTONDOWN) {
                            redraw = 1;
                            switch (ev.cbutton.button) {
                            case SDL_CONTROLLER_BUTTON_A: play_selected(opts, &model); break;
                            case SDL_CONTROLLER_BUTTON_START: send_transport(opts, "TOGGLE"); break;
                            case SDL_CONTROLLER_BUTTON_LEFTSHOULDER: tc_model_tab_prev(&model); break;
                            case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: tc_model_tab_next(&model); break;
                            case SDL_CONTROLLER_BUTTON_DPAD_UP: tc_model_move_selection(&model, -1); break;
                            case SDL_CONTROLLER_BUTTON_DPAD_DOWN: tc_model_move_selection(&model, 1); break;
                            case SDL_CONTROLLER_BUTTON_BACK: model.active_tab = TC_TAB_MOOD; break;
                            default: break;
                            }
                        }
                        if (ev.type == SDL_WINDOWEVENT &&
                            ev.window.event == SDL_WINDOWEVENT_EXPOSED) redraw = 1;
                    } while (SDL_PollEvent(&ev));
                }
                if (tex != NULL) SDL_DestroyTexture(tex);
                if (ren != NULL) SDL_DestroyRenderer(ren);
                SDL_DestroyWindow(win);
            } else {
                fprintf(stderr, "tpd: cannot create window: %s\n", SDL_GetError());
                rc = 1;
            }
            SDL_Quit();
        } else {
            fprintf(stderr, "tpd: SDL initialization failed: %s\n", SDL_GetError());
            rc = 1;
        }
#endif
    }

    lv_deinit();
    free(fb);
    free(lv_buf);
    if (has_lib) tc_library_close(&lib);
    tc_model_free(&model);
    return rc;
}
