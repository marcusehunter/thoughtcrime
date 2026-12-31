/* SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 */
/*
 * Draws tc_app with LVGL and turns keys, pointer and gamepad into actions.
 * The widgets are rebuilt from the state on every change; only rows on screen
 * exist, and input is matched against the rectangles recorded while drawing.
 */
#include "platform/tc_platform.h"
#ifdef TC_FRAMEBUFFER_OUTPUT
#include "platform/tc_framebuffer.h"
#endif
#include "ui/tc_ui.h"

#include "common/tc_version.h"
#include "ui/tc_app.h"
#include "ui/tc_theme.h"
#include "ui/tc_views.h"

#include "lvgl.h"
#ifndef TC_FRAMEBUFFER_OUTPUT
#include <SDL.h>
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define HITS 512

LV_FONT_DECLARE(tc_font_ext)

typedef struct hit {
    int x, y, w, h;
    tc_action act;
    long arg;
} hit;

typedef struct region { /* a list on screen, for wheel and drag */
    int x, y, w, h, row_h;
    tc_list *list;
    uint32_t count;
} region;

typedef struct ui {
    tc_app app;
    hit hits[HITS];
    int hit_count;
    region regions[5];
    int region_count;
    int menu_x, menu_y;
    int w, h;
    uint32_t *fb;
    lv_display_t *disp;
    lv_font_t font, ext, hebrew;
} ui;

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

/* ---- primitives ------------------------------------------------------- */

static lv_obj_t *fill(int x, int y, int w, int h, uint32_t rgb) {
    lv_obj_t *o = lv_obj_create(lv_screen_active());
    lv_obj_remove_style_all(o);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w > 0 ? w : 0, h > 0 ? h : 0);
    lv_obj_set_style_bg_color(o, lv_color_hex(rgb), 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    return o;
}

static void selection(int x, int y, int w, int h) {
    lv_obj_t *o = fill(x, y, w, h, TC_COL_SEL_START);
    lv_obj_set_style_bg_grad_color(o, lv_color_hex(TC_COL_SEL_END), 0);
    lv_obj_set_style_bg_grad_dir(o, LV_GRAD_DIR_VER, 0);
}

/* 1 px two-tone bevel: light top and left, shadow bottom and right. */
static void bevel(int x, int y, int w, int h, uint32_t rgb, int pressed) {
    uint32_t top = pressed ? TC_COL_BEVEL_DARK : TC_COL_BEVEL_LIGHT;
    uint32_t bottom = pressed ? TC_COL_BEVEL_LIGHT : TC_COL_BEVEL_DARK;
    fill(x, y, w, h, rgb);
    fill(x, y, w, 1, top);
    fill(x, y, 1, h, top);
    fill(x, y + h - 1, w, 1, bottom);
    fill(x + w - 1, y, 1, h, bottom);
}

static void text(int x, int y, int w, const char *s, uint32_t rgb,
                 lv_text_align_t align) {
    lv_obj_t *l;
    if (w < 8) return;
    l = lv_label_create(lv_screen_active());
    lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_pos(l, x, y);
    lv_obj_set_size(l, w, 18);
    lv_obj_set_style_text_color(l, lv_color_hex(rgb), 0);
    lv_obj_set_style_text_align(l, align, 0);
    lv_label_set_text(l, s);
}

static void add_hit(ui *u, int x, int y, int w, int h, tc_action act, long arg) {
    if (u->hit_count < HITS) {
        hit *p = &u->hits[u->hit_count++];
        p->x = x; p->y = y; p->w = w; p->h = h;
        p->act = act; p->arg = arg;
    }
}

static void button(ui *u, int x, int y, int w, int h, const char *label,
                   int active, tc_action act, long arg) {
    if (active) {
        bevel(x, y, w, h, TC_COL_SEL_END, 1);
        selection(x + 1, y + 1, w - 2, h - 2);
    } else {
        bevel(x, y, w, h, TC_COL_CONTROL, 0);
    }
    text(x + 2, y + (h - 17) / 2, w - 4, label, TC_COL_TEXT, LV_TEXT_ALIGN_CENTER);
    add_hit(u, x, y, w, h, act, arg);
}

static void bar(int x, int y, int w, int h, double frac) {
    int n;
    if (frac < 0.0) frac = 0.0;
    if (frac > 1.0) frac = 1.0;
    n = (int)((double)(w - 4) * frac);
    bevel(x, y, w, h, TC_COL_WINDOW, 1);
    if (n > 0) selection(x + 2, y + 2, n, h - 4);
}

static void clock_text(char *out, size_t cap, uint64_t ms) {
    snprintf(out, cap, "%u:%02u", (unsigned)(ms / 60000u),
             (unsigned)(ms / 1000u % 60u));
}

static int row_height(const ui *u) {
    return u->app.model.layout == TC_LAYOUT_COMPACT ? 18 : 20;
}

/* ---- lists ------------------------------------------------------------- */

static void track_row(ui *u, uint32_t track, int x, int y, int w, int columns) {
    tc_app *a = &u->app;
    tc_track_rec tr;
    char line[320], time[16];
    int stars;
    if (tc_library_get_track(&a->lib, track, &tr) != TC_OK) return;
    if (a->st.connected && track == a->st.idx && a->st.state[0] == 'p')
        text(x, y, 16, a->st.state[1] == 'l' ? LV_SYMBOL_PLAY : LV_SYMBOL_PAUSE,
             TC_COL_TEXT, LV_TEXT_ALIGN_LEFT);
    x += 18;
    w -= 18;
    clock_text(time, sizeof(time), tr.duration_ms);
    stars = columns ? tc_app_rating(a, track) : 0;
    if (columns) {
        int title_w = (w - 110) * 6 / 10;
        text(x, y, title_w - 6, tc_library_str(&a->lib, tr.title_str),
             TC_COL_TEXT, LV_TEXT_ALIGN_LEFT);
        text(x + title_w, y, w - title_w - 116,
             tc_library_str(&a->lib, tr.artist_str), TC_COL_TEXT_MUTED,
             LV_TEXT_ALIGN_LEFT);
        snprintf(line, sizeof(line), "%.*s", stars * 3,
                 "\xE2\x98\x85\xE2\x98\x85\xE2\x98\x85\xE2\x98\x85\xE2\x98\x85");
        text(x + w - 110, y, 60, line, TC_COL_TEXT, LV_TEXT_ALIGN_LEFT);
    } else {
        snprintf(line, sizeof(line), "%.150s - %.150s",
                 tc_library_str(&a->lib, tr.title_str),
                 tc_library_str(&a->lib, tr.artist_str));
        text(x, y, w - 54, line, TC_COL_TEXT, LV_TEXT_ALIGN_LEFT);
    }
    text(x + w - 50, y, 46, time, TC_COL_TEXT_MUTED, LV_TEXT_ALIGN_RIGHT);
}

static void draw_list(ui *u, int pane, int x, int y, int w, int h) {
    tc_app *a = &u->app;
    tc_list *l = pane < 3 ? &a->list[pane] :
                 pane == TC_PANE_TRACK ? &a->tracks : &a->queue_list;
    uint32_t count = pane < 3 ? a->column_count[pane] + 1u :
                     pane == TC_PANE_TRACK ? a->model.visible_count
                                           : a->queue_count;
    int rh = row_height(u);
    int focus = pane == TC_PANE_QUEUE || pane == (int)a->model.active_pane;
    uint32_t i;
    region *r = &u->regions[u->region_count < 5 ? u->region_count++ : 4];

    bevel(x, y, w, h, TC_COL_PANEL, 1);
    l->rows = (uint32_t)((h - 4) / rh);
    if (l->rows == 0) l->rows = 1;
    if (count <= l->rows) l->top = 0;
    else if (l->top > count - l->rows) l->top = count - l->rows;
    r->x = x; r->y = y; r->w = w; r->h = h; r->row_h = rh;
    r->list = l; r->count = count;

    if (count == 0) {
        text(x + 8, y + 6, w - 16,
             pane == TC_PANE_QUEUE ? "The queue is empty" :
             !a->has_lib ? "No library yet. Run: mom --scan <music folder>" :
             "No matches", TC_COL_TEXT_MUTED, LV_TEXT_ALIGN_LEFT);
        return;
    }
    for (i = 0; i < l->rows && l->top + i < count; i++) {
        uint32_t row = l->top + i;
        int ry = y + 2 + (int)i * rh;
        if (row == l->sel) {
            if (focus) selection(x + 2, ry, w - 4, rh);
            else fill(x + 2, ry, w - 4, rh, TC_COL_CONTROL);
        }
        if (pane < 3)
            text(x + 6, ry + 1, w - 14, tc_app_column_name(a, pane, row),
                 TC_COL_TEXT, LV_TEXT_ALIGN_LEFT);
        else
            track_row(u, pane == TC_PANE_TRACK ? a->model.visible_tracks[row]
                                               : a->queue[row],
                      x + 6, ry + 1, w - 14, w >= 560);
        add_hit(u, x + 2, ry, w - 4, rh, TC_ACT_ROW, TC_ROW(pane, row));
    }
    if (count > l->rows) {
        int track_h = h - 4;
        int thumb = (int)((uint64_t)track_h * l->rows / count);
        int at = (int)((uint64_t)track_h * l->top / count);
        if (thumb < 8) thumb = 8;
        if (at > track_h - thumb) at = track_h - thumb;
        fill(x + w - 4, y + 2 + at, 2, thumb, TC_COL_TEXT_MUTED);
    }
}

/* ---- tabs -------------------------------------------------------------- */

static void draw_library(ui *u, int y, int h) {
    static const char *const names[4] = { "Genre", "Artist", "Album", "Tracks" };
    tc_app *a = &u->app;
    int pane = (int)a->model.active_pane;
    if (a->model.layout == TC_LAYOUT_DESKTOP) {
        int col_h = h * 38 / 100, col_w = (u->w - 16) / 3, i;
        for (i = 0; i < 3; i++)
            draw_list(u, i, 4 + i * (col_w + 4), y, col_w, col_h);
        draw_list(u, TC_PANE_TRACK, 4, y + col_h + 4, u->w - 8, h - col_h - 4);
    } else {
        int i, bw = (u->w - 8) / 4;
        /* One column at a time; this strip says which. */
        for (i = 0; i < 4; i++)
            button(u, 4 + i * bw, y, bw - 2, 20, names[i], pane == i,
                   TC_ACT_PANE, i);
        draw_list(u, pane, 4, y + 24, u->w - 8, h - 24);
    }
}

static void draw_time(ui *u, int y, int h) {
    static const char *const keys[4] = { "genre", "artist", "album", "track" };
    static const char *const names[4] = { "Genre", "Artist", "Album", "Song" };
    tc_app *a = &u->app;
    int cw = (u->w - 8) / 6, i, ty;
    char line[320];
    for (i = 0; i < TC_APP_BLOCKS; i++)
        button(u, 4 + i % 6 * cw, y + i / 6 * 28, cw - 2, 26,
               tc_time_block_label(i) + (cw < 90 ? 5 : 0), i == a->block,
               TC_ACT_BLOCK, i);
    bevel(4, y + 60, u->w - 8, h - 60, TC_COL_PANEL, 1);
    ty = y + 66;
    snprintf(line, sizeof(line), "%s (top row weekdays, bottom weekends)",
             tc_time_block_label(a->block));
    text(12, ty, u->w - 24, line, TC_COL_TEXT, LV_TEXT_ALIGN_LEFT);
    ty += 24;
    if (!a->top[0] || strstr(a->top, "\nempty\t")) {
        text(12, ty, u->w - 24,
             a->top[0] ? "No listening history yet" : "The daemon is not running",
             TC_COL_TEXT_MUTED, LV_TEXT_ALIGN_LEFT);
        return;
    }
    {
        const char *status = strstr(a->top, "\nstatus\t");
        const char *plays = strstr(a->top, "\nsmart_n\t");
        snprintf(line, sizeof(line), "%s, %lu smart picks",
                 status && status[8] == 'c' ? "Confident" : "Still learning",
                 plays ? strtoul(plays + 9, NULL, 10) : 0ul);
        text(12, ty, u->w - 24, line, TC_COL_TEXT_MUTED, LV_TEXT_ALIGN_LEFT);
        ty += 24;
    }
    for (i = 0; i < 4; i++) {
        char key[16];
        const char *p, *name = "";
        uint32_t id;
        tc_genre_rec g;
        tc_artist_rec ar;
        tc_album_rec al;
        tc_track_rec tr;
        snprintf(key, sizeof(key), "\n%s\t", keys[i]);
        p = strstr(a->top, key);
        if (!p) continue;
        id = (uint32_t)strtoul(p + strlen(key), NULL, 10);
        if (i == 0 && tc_library_get_genre(&a->lib, id, &g) == TC_OK)
            name = tc_library_str(&a->lib, g.name_str);
        if (i == 1 && tc_library_get_artist(&a->lib, id, &ar) == TC_OK)
            name = tc_library_str(&a->lib, ar.name_str);
        if (i == 2 && tc_library_get_album(&a->lib, id, &al) == TC_OK)
            name = tc_library_str(&a->lib, al.title_str);
        if (i == 3 && tc_library_get_track(&a->lib, id, &tr) == TC_OK)
            name = tc_library_str(&a->lib, tr.title_str);
        snprintf(line, sizeof(line), "%s: %.280s", names[i], name);
        text(12, ty, u->w - 24, line, TC_COL_TEXT, LV_TEXT_ALIGN_LEFT);
        ty += 20;
    }
}

static void draw_mood(ui *u, int y, int h) {
    tc_app *a = &u->app;
    int size = h < u->w / 2 ? h : u->w / 2;
    int x = 4, sx = size + 12, sw = u->w - size - 16, i, cols, bw, sy;
    char line[96];

    bevel(x, y, size, size, TC_COL_PANEL, 1);
    fill(x + size / 2, y + 2, 1, size - 4, TC_COL_BEVEL_LIGHT);
    fill(x + 2, y + size / 2, size - 4, 1, TC_COL_BEVEL_LIGHT);
    text(x, y + 4, size, "energetic", TC_COL_TEXT_MUTED, LV_TEXT_ALIGN_CENTER);
    text(x, y + size - 20, size, "quiet", TC_COL_TEXT_MUTED, LV_TEXT_ALIGN_CENTER);
    text(x + 4, y + size / 2 + 2, 60, "dark", TC_COL_TEXT_MUTED, LV_TEXT_ALIGN_LEFT);
    text(x + size - 64, y + size / 2 + 2, 60, "bright", TC_COL_TEXT_MUTED,
         LV_TEXT_ALIGN_RIGHT);
    add_hit(u, x, y, size, size, TC_ACT_PAD, 0);
    /* The set mood, and the keyboard and gamepad cursor. */
    if (a->st.mood_set)
        selection(x + (int)((a->st.mood_b + 1.0) / 2.0 * (size - 10)),
                  y + (int)((1.0 - a->st.mood_e) / 2.0 * (size - 10)), 10, 10);
    {
        int cx = x + (int)((a->pad_b + 1.0) / 2.0 * (size - 10));
        int cy = y + (int)((1.0 - a->pad_e) / 2.0 * (size - 10));
        fill(cx, cy + 4, 10, 2, TC_COL_TEXT);
        fill(cx + 4, cy, 2, 10, TC_COL_TEXT);
    }

    cols = sw >= 300 ? 4 : 2;
    bw = sw / cols;
    for (i = 0; i < (int)a->moods.mood_point_count && i < 12; i++)
        button(u, sx + i % cols * bw, y + i / cols * 26, bw - 4, 24,
               a->moods.mood_points[i].name, 0, TC_ACT_POINT, i);
    sy = y + (i + cols - 1) / cols * 26 + 6;
    button(u, sx, sy, sw / 2 - 2, 24, a->st.lift ? "Lift" : "Match", a->st.lift,
           TC_ACT_LIFT, 0);
    button(u, sx + sw / 2 + 2, sy, sw / 2 - 2, 24,
           a->st.private_mode ? "Private: on" : "Private: off",
           a->st.private_mode, TC_ACT_PRIVATE, 0);
    sy += 28;
    button(u, sx, sy, 24, 24, "-", 0, TC_ACT_FOCUS, -1);
    snprintf(line, sizeof(line), sw < 300 ? "%.1f" : "Focus %.1f", a->st.focus);
    text(sx + 28, sy + 3, sw / 2 - 58, line, TC_COL_TEXT, LV_TEXT_ALIGN_CENTER);
    button(u, sx + sw / 2 - 26, sy, 24, 24, "+", 0, TC_ACT_FOCUS, 1);
    button(u, sx + sw / 2 + 2, sy, sw / 2 - 2, 24, "Clear mood", 0,
           TC_ACT_MOOD_CLEAR, 0);
    sy += 28;
    if (sy + 18 <= y + h) {
        if (a->st.mood_set)
            snprintf(line, sizeof(line), "Mood: energy %+.1f, brightness %+.1f",
                     a->st.mood_e, a->st.mood_b);
        else
            snprintf(line, sizeof(line), "No mood set");
        text(sx, sy, sw, line, TC_COL_TEXT_MUTED, LV_TEXT_ALIGN_LEFT);
    }
}

/* ---- chrome ------------------------------------------------------------ */

static void draw_top(ui *u) {
    static const char *const tabs[TC_TAB_COUNT] = { "Library", "Time", "Mood", "Queue" };
    tc_app *a = &u->app;
    int tw = a->model.layout == TC_LAYOUT_COMPACT ? 56 : 74;
    int i, sx, sw;
    bevel(0, 0, u->w, 28, TC_COL_PANEL, 0);
    for (i = 0; i < TC_TAB_COUNT; i++)
        button(u, 4 + i * (tw + 2), 4, tw, 20, tabs[i],
               i == (int)a->model.active_tab, TC_ACT_TAB, i);
    sx = 4 + TC_TAB_COUNT * (tw + 2) + 6;
    sw = u->w - sx - 4;
    if (sw > 60) {
        char line[TC_SEARCH_MAX + 4];
        bevel(sx, 4, sw, 20, TC_COL_WINDOW, 1);
        snprintf(line, sizeof(line), "%s%s", a->model.search_query,
                 a->search_focus ? "_" : "");
        text(sx + 6, 5, sw - 12, line[0] ? line : "Search ( / )",
             line[0] ? TC_COL_TEXT : TC_COL_TEXT_MUTED, LV_TEXT_ALIGN_LEFT);
        add_hit(u, sx, 4, sw, 20, TC_ACT_SEARCH, 0);
    }
}

static void draw_transport(ui *u, int y) {
    tc_app *a = &u->app;
    int compact = a->model.layout == TC_LAYOUT_COMPACT;
    int bw = compact ? 26 : 32, vw = compact ? 56 : 100;
    int x = 4, sx, sw, right;
    tc_track_rec tr;
    uint64_t total = 0;
    char line[320], t[16];
    int playing = strcmp(a->st.state, "playing") == 0;

    bevel(0, y, u->w, 50, TC_COL_PANEL, 0);
    button(u, x, y + 4, bw, 20, LV_SYMBOL_PREV, 0, TC_ACT_PREV, 0);
    x += bw + 2;
    button(u, x, y + 4, bw, 20, playing ? LV_SYMBOL_PAUSE : LV_SYMBOL_PLAY,
           playing, TC_ACT_TOGGLE, 0);
    x += bw + 2;
    button(u, x, y + 4, bw, 20, LV_SYMBOL_NEXT, 0, TC_ACT_NEXT, 0);
    x += bw + 2;
    button(u, x, y + 4, bw, 20, LV_SYMBOL_STOP, 0, TC_ACT_STOP, 0);
    x += bw + 6;

    if (a->has_lib && a->st.connected &&
        tc_library_get_track(&a->lib, a->st.idx, &tr) == TC_OK)
        total = tr.duration_ms;
    clock_text(t, sizeof(t), a->st.pos_ms);
    text(x, y + 5, 42, t, TC_COL_TEXT, LV_TEXT_ALIGN_RIGHT);
    sx = x + 46;
    sw = u->w - sx - 46 - vw - 40;
    if (sw > 30) {
        bar(sx, y + 8, sw, 12, total ? (double)a->st.pos_ms / (double)total : 0.0);
        add_hit(u, sx, y + 4, sw, 20, TC_ACT_SEEK, 0);
    }
    clock_text(t, sizeof(t), total);
    text(sx + sw + 4, y + 5, 42, t, TC_COL_TEXT, LV_TEXT_ALIGN_LEFT);
    text(u->w - vw - 38, y + 5, 30, "Vol", TC_COL_TEXT_MUTED, LV_TEXT_ALIGN_RIGHT);
    bar(u->w - vw - 4, y + 8, vw, 12, a->st.volume / 100.0);
    add_hit(u, u->w - vw - 4, y + 4, vw, 20, TC_ACT_VOLUME, 0);

    right = u->w - 4;
    right -= compact ? 40 : 102;
    button(u, right, y + 27, compact ? 40 : 102, 20,
           compact ? "Quit" : "Quit daemon", 0, TC_ACT_QUIT_ALL, 0);
    right -= 42;
    button(u, right, y + 27, 40, 20, "Why", a->why_open, TC_ACT_WHY, 0);
    right -= compact ? 52 : 90;
    snprintf(line, sizeof(line), "%s%s", compact ? "" : "Repeat: ",
             a->st.repeat[0] ? a->st.repeat : "off");
    button(u, right, y + 27, compact ? 50 : 88, 20, line, 0, TC_ACT_REPEAT, 0);
    right -= compact ? 54 : 122;
    snprintf(line, sizeof(line), "%s%s", compact ? "" : "Shuffle: ",
             a->st.shuffle[0] ? a->st.shuffle : "off");
    button(u, right, y + 27, compact ? 52 : 120, 20, line, 0, TC_ACT_SHUFFLE, 0);

    if (a->note[0])
        snprintf(line, sizeof(line), "%s", a->note);
    else if (!a->st.connected)
        snprintf(line, sizeof(line), "Daemon stopped. Play starts it.");
    else if (total)
        snprintf(line, sizeof(line), "%.150s - %.150s",
                 tc_library_str(&a->lib, tr.title_str),
                 tc_library_str(&a->lib, tr.artist_str));
    else
        line[0] = '\0';
    text(8, y + 29, right - 12, line,
         a->note[0] || !a->st.connected ? TC_COL_TEXT_MUTED : TC_COL_TEXT,
         LV_TEXT_ALIGN_LEFT);
}

static void draw_why(ui *u) {
    tc_app *a = &u->app;
    int w = u->w < 320 ? u->w - 8 : 300, x = (u->w - w) / 2, y = 32, n = 0;
    const char *p = strchr(a->why, '\n');
    int rows = 0, height;
    const char *c;
    for (c = a->why; *c; c++) rows += *c == '\n';
    height = 36 + 18 * (rows > 2 ? rows - 2 : 1); /* not "OK" and "." */
    if (height > u->h - 90) height = u->h - 90;
    add_hit(u, 0, 0, u->w, u->h, TC_ACT_BACK, 0);
    bevel(x, y, w, height, TC_COL_CONTROL, 0);
    text(x + 8, y + 6, w - 16, "Why this track?", TC_COL_TEXT, LV_TEXT_ALIGN_LEFT);
    if (!p) text(x + 8, y + 28, w - 16, "The daemon is not running",
                 TC_COL_TEXT_MUTED, LV_TEXT_ALIGN_LEFT);
    while (p && p[1] && p[1] != '.' && 28 + n * 18 < height - 16) {
        const char *tab = strchr(p + 1, '\t'), *end = strchr(p + 1, '\n');
        char key[48], value[48];
        if (!tab || !end || tab > end) break;
        snprintf(key, sizeof(key), "%.*s", (int)(tab - p - 1), p + 1);
        snprintf(value, sizeof(value), "%.*s", (int)(end - tab - 1), tab + 1);
        text(x + 8, y + 28 + n * 18, w / 2, key, TC_COL_TEXT_MUTED,
             LV_TEXT_ALIGN_LEFT);
        text(x + w / 2, y + 28 + n * 18, w / 2 - 8, value, TC_COL_TEXT,
             LV_TEXT_ALIGN_LEFT);
        n++;
        p = end;
    }
}

static void draw_menu(ui *u) {
    tc_app *a = &u->app;
    int w = 150, rh = 20, h = TC_APP_MENU * rh + 4, i;
    int x = u->menu_x, y = u->menu_y;
    if (x + w > u->w) x = u->w - w;
    if (y + h > u->h) y = u->h - h;
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    add_hit(u, 0, 0, u->w, u->h, TC_ACT_BACK, 0);
    bevel(x, y, w, h, TC_COL_CONTROL, 0);
    for (i = 0; i < TC_APP_MENU; i++) {
        if (i == a->menu_sel) selection(x + 2, y + 2 + i * rh, w - 4, rh);
        text(x + 10, y + 3 + i * rh, w - 16, tc_app_menu_label(i), TC_COL_TEXT,
             LV_TEXT_ALIGN_LEFT);
        add_hit(u, x + 2, y + 2 + i * rh, w - 4, rh, TC_ACT_MENU_ITEM, i);
    }
}

static void draw(ui *u) {
    lv_obj_t *screen = lv_screen_active();
    tc_app *a = &u->app;
    int top = 32, height = u->h - 32 - 54;
    lv_obj_clean(screen);
    u->hit_count = u->region_count = 0;
    lv_obj_set_style_bg_color(screen, lv_color_hex(TC_COL_WINDOW), 0);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);
    lv_obj_set_style_text_font(screen, &u->font, 0);
    lv_obj_set_scrollable(screen, false);
    draw_top(u);
    if (a->model.active_tab == TC_TAB_LIBRARY) {
        draw_library(u, top, height);
    } else if (a->model.active_tab == TC_TAB_TIME) {
        draw_time(u, top, height);
    } else if (a->model.active_tab == TC_TAB_MOOD) {
        draw_mood(u, top, height);
    } else {
        draw_list(u, TC_PANE_QUEUE, 4, top, u->w - 8, height - 28);
        button(u, u->w - 220, top + height - 24, 90, 22, "Remove", 0,
               TC_ACT_QUEUE_REMOVE, 0);
        button(u, u->w - 124, top + height - 24, 120, 22, "Clear queue", 0,
               TC_ACT_QUEUE_CLEAR, 0);
    }
    draw_transport(u, u->h - 50);
    if (a->why_open) draw_why(u);
    if (a->menu_open) draw_menu(u);
    lv_refr_now(u->disp);
}

static void flush(lv_display_t *disp, const lv_area_t *area, uint8_t *map) {
    (void)area;
    (void)map; /* LVGL draws straight into our frame */
    lv_display_flush_ready(disp);
}

static int set_size(ui *u, int w, int h) {
    uint32_t *fb = (uint32_t *)calloc((size_t)w * (size_t)h, sizeof(uint32_t));
    if (!fb) return 0;
    u->w = w;
    u->h = h;
    lv_display_set_resolution(u->disp, w, h);
    lv_display_set_buffers(u->disp, fb, NULL,
                           (uint32_t)((size_t)w * (size_t)h * sizeof(uint32_t)),
                           LV_DISPLAY_RENDER_MODE_FULL);
    free(u->fb);
    u->fb = fb;
    tc_model_resize(&u->app.model, w, h);
    return 1;
}

/* ---- pointer ------------------------------------------------------------ */

static const hit *hit_at(const ui *u, int x, int y) {
    int i;
    for (i = u->hit_count - 1; i >= 0; i--) {
        const hit *p = &u->hits[i];
        if (x >= p->x && x < p->x + p->w && y >= p->y && y < p->y + p->h) return p;
    }
    return NULL;
}

#ifndef TC_FRAMEBUFFER_OUTPUT
static void click(ui *u, int x, int y, int menu, int twice) {
    const hit *p = hit_at(u, x, y);
    tc_action act;
    long arg;
    if (!p) return;
    act = p->act;
    arg = p->arg;
    if (act == TC_ACT_SEEK) arg = (long)(x - p->x) * 1000 / p->w;
    if (act == TC_ACT_VOLUME) arg = (long)(x - p->x) * 101 / p->w;
    if (act == TC_ACT_PAD)
        arg = TC_PAD((long)(x - p->x) * 1000 / (p->w - 1),
                     (long)(y - p->y) * 1000 / (p->h - 1));
    tc_app_do(&u->app, act, arg);
    if (act == TC_ACT_ROW && arg % 8 >= TC_PANE_TRACK) {
        if (menu) {
            u->menu_x = x;
            u->menu_y = y;
            tc_app_do(&u->app, TC_ACT_MENU, 0);
        } else if (twice) {
            tc_app_do(&u->app, TC_ACT_SELECT, 0);
        }
    }
}

static region *region_at(ui *u, int x, int y) {
    int i;
    for (i = 0; i < u->region_count; i++) {
        region *r = &u->regions[i];
        if (x >= r->x && x < r->x + r->w && y >= r->y && y < r->y + r->h) return r;
    }
    return NULL;
}

static void scroll(region *r, long rows) {
    long top, max;
    if (!r) return;
    max = (long)r->count - (long)r->list->rows;
    top = (long)r->list->top + rows;
    if (top > max) top = max;
    if (top < 0) top = 0;
    r->list->top = (uint32_t)top;
}

/* ---- SDL ---------------------------------------------------------------- */

static tc_action key_action(const ui *u, SDL_Keycode key, Uint16 mod) {
    int typing = u->app.search_focus;
    int ctrl = (mod & KMOD_CTRL) != 0;
    switch (key) {
    case SDLK_UP: return TC_ACT_UP;
    case SDLK_DOWN: return TC_ACT_DOWN;
    case SDLK_LEFT: return TC_ACT_LEFT;
    case SDLK_RIGHT: return TC_ACT_RIGHT;
    case SDLK_PAGEUP: return TC_ACT_PAGE_UP;
    case SDLK_PAGEDOWN: return TC_ACT_PAGE_DOWN;
    case SDLK_RETURN: case SDLK_KP_ENTER: return TC_ACT_SELECT;
    case SDLK_ESCAPE: case SDLK_AC_BACK: return TC_ACT_BACK;
    case SDLK_BACKSPACE: return typing ? TC_ACT_ERASE : TC_ACT_BACK;
    case SDLK_TAB: return (mod & KMOD_SHIFT) ? TC_ACT_TAB_PREV : TC_ACT_TAB_NEXT;
    case SDLK_APPLICATION: return TC_ACT_MENU;
    case SDLK_AUDIOPLAY: return TC_ACT_TOGGLE;
    case SDLK_AUDIONEXT: return TC_ACT_NEXT;
    case SDLK_AUDIOPREV: return TC_ACT_PREV;
    case SDLK_AUDIOSTOP: return TC_ACT_STOP;
    default: break;
    }
    if (ctrl && key == SDLK_q) return TC_ACT_QUIT_ALL;
    if (ctrl && key == SDLK_f) return TC_ACT_SEARCH;
    if (typing || ctrl) return TC_ACT_NONE;
    switch (key) {
    case SDLK_SPACE: return TC_ACT_TOGGLE;
    case SDLK_SLASH: return TC_ACT_SEARCH;
    case SDLK_n: return TC_ACT_NEXT;
    case SDLK_p: return TC_ACT_PREV;
    case SDLK_q: return TC_ACT_QUEUE;
    case SDLK_r: return TC_ACT_RATE;
    case SDLK_m: return TC_ACT_MENU;
    case SDLK_w: return TC_ACT_WHY;
    case SDLK_s: return TC_ACT_SHUFFLE;
    case SDLK_e: return TC_ACT_REPEAT;
    case SDLK_l: return TC_ACT_LIFT;
    case SDLK_MINUS: case SDLK_KP_MINUS: return TC_ACT_VOL_DOWN;
    case SDLK_EQUALS: case SDLK_PLUS: case SDLK_KP_PLUS: return TC_ACT_VOL_UP;
    case SDLK_LEFTBRACKET: return TC_ACT_SEEK_BACK;
    case SDLK_RIGHTBRACKET: return TC_ACT_SEEK_FWD;
    default: return TC_ACT_NONE;
    }
}

static tc_action pad_action(Uint8 b) {
    switch (b) {
    case SDL_CONTROLLER_BUTTON_A: return TC_ACT_SELECT;
    case SDL_CONTROLLER_BUTTON_B: return TC_ACT_BACK;
    case SDL_CONTROLLER_BUTTON_X: return TC_ACT_QUEUE;
    case SDL_CONTROLLER_BUTTON_Y: return TC_ACT_RATE;
    case SDL_CONTROLLER_BUTTON_START: return TC_ACT_TOGGLE;
    case SDL_CONTROLLER_BUTTON_BACK: return TC_ACT_MOOD_TAB;
    case SDL_CONTROLLER_BUTTON_LEFTSHOULDER: return TC_ACT_TAB_PREV;
    case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: return TC_ACT_TAB_NEXT;
    case SDL_CONTROLLER_BUTTON_LEFTSTICK: return TC_ACT_SHUFFLE;
    case SDL_CONTROLLER_BUTTON_RIGHTSTICK: return TC_ACT_REPEAT;
    case SDL_CONTROLLER_BUTTON_DPAD_UP: return TC_ACT_UP;
    case SDL_CONTROLLER_BUTTON_DPAD_DOWN: return TC_ACT_DOWN;
    case SDL_CONTROLLER_BUTTON_DPAD_LEFT: return TC_ACT_LEFT;
    case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: return TC_ACT_RIGHT;
    default: return TC_ACT_NONE;
    }
}

static int run_window(ui *u) {
    SDL_Window *window;
    SDL_Renderer *renderer = NULL;
    SDL_Texture *texture = NULL;
    tc_app *a = &u->app;
    int redraw = 1, resized = 1, i;
    int down = 0, dragged = 0, press_x = 0, press_y = 0, drag_y = 0;
    int guide_down = 0, back_down = 0, start_down = 0;
    int kmsdrm = 0, first_kms_present = 1, logged_draw_err = 0;
    Uint32 pressed_at = 0;
    region *drag = NULL;

    SDL_SetMainReady();
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER) != 0) {
        fprintf(stderr, "%s: SDL: %s\n", TC_TPD_NAME, SDL_GetError());
        return 1;
    }
    {
        const char *drv = SDL_GetCurrentVideoDriver();
        Uint32 win_flags;
        kmsdrm = drv != NULL && strcmp(drv, "kmsdrm") == 0;
        /* The frame is drawn in software, so avoid loading GL on desktop.
         * KMSDRM has no window framebuffer, so it needs an accelerated renderer. */
        if (!kmsdrm) SDL_SetHint(SDL_HINT_FRAMEBUFFER_ACCELERATION, "0");
        SDL_StopTextInput(); /* on only while the search box has the focus */
        for (i = 0; i < SDL_NumJoysticks(); i++)
            if (SDL_IsGameController(i)) (void)SDL_GameControllerOpen(i);
        win_flags = kmsdrm ? SDL_WINDOW_FULLSCREEN_DESKTOP : SDL_WINDOW_RESIZABLE;
        window = SDL_CreateWindow(TC_APP_NAME, SDL_WINDOWPOS_CENTERED,
                                  SDL_WINDOWPOS_CENTERED, u->w, u->h, win_flags);
        if (window) {
            if (kmsdrm) {
                renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED);
                if (!renderer)
                    renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE);
            } else {
                renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE);
                if (!renderer)
                    renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED);
            }
        }
        if (renderer) {
            SDL_RendererInfo rinfo;
            memset(&rinfo, 0, sizeof(rinfo));
            (void)SDL_GetRendererInfo(renderer, &rinfo);
            fprintf(stderr, "%s: video=%s renderer=%s flags=0x%x size=%dx%d\n",
                    TC_TPD_NAME, drv ? drv : "none",
                    rinfo.name ? rinfo.name : "unknown",
                    (unsigned)rinfo.flags, u->w, u->h);
            fflush(stderr);
        }
    }
    if (!renderer) {
        fprintf(stderr, "%s: window: %s\n", TC_TPD_NAME, SDL_GetError());
        fflush(stderr);
        SDL_Quit();
        return 1;
    }
    if (!kmsdrm) {
        SDL_SetWindowMinimumSize(window, u->w < 480 ? u->w : 480,
                                 u->h < 320 ? u->h : 320);
    }

    while (!a->quit) {
        SDL_Event ev;
        if (resized) {
            if (texture) SDL_DestroyTexture(texture);
            texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888,
                                        SDL_TEXTUREACCESS_STREAMING, u->w, u->h);
            if (!texture) {
                fprintf(stderr, "%s: texture: %s\n", TC_TPD_NAME, SDL_GetError());
                fflush(stderr);
                break;
            }
            (void)SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_NONE);
            resized = 0;
            redraw = 1;
        }
        if (redraw) {
            draw(u);
            if (SDL_UpdateTexture(texture, NULL, u->fb, u->w * 4) != 0 && !logged_draw_err) {
                fprintf(stderr, "%s: update texture: %s\n", TC_TPD_NAME, SDL_GetError());
                fflush(stderr);
                logged_draw_err = 1;
            }
            (void)SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
            (void)SDL_RenderClear(renderer);
            if (SDL_RenderCopy(renderer, texture, NULL, NULL) != 0 && !logged_draw_err) {
                fprintf(stderr, "%s: render copy: %s\n", TC_TPD_NAME, SDL_GetError());
                fflush(stderr);
                logged_draw_err = 1;
            }
            SDL_RenderPresent(renderer);
            if (kmsdrm && first_kms_present) {
                /* Present twice on initial KMSDRM frame for double-buffered EGL swap. */
                (void)SDL_RenderCopy(renderer, texture, NULL, NULL);
                SDL_RenderPresent(renderer);
                first_kms_present = 0;
            }
            redraw = 0;
        }
        /* The daemon is asked twice a second while playing, else once. */
        if (!SDL_WaitEventTimeout(&ev, a->st.state[1] == 'l' ? 500 : 1000)) {
            redraw = tc_app_poll(a);
            continue;
        }
        do {
            tc_action act = TC_ACT_NONE;
            switch (ev.type) {
            case SDL_QUIT: a->quit = 1; break;
            case SDL_CONTROLLERDEVICEADDED:
                if (SDL_IsGameController(ev.cdevice.which))
                    (void)SDL_GameControllerOpen(ev.cdevice.which);
                break;
            case SDL_CONTROLLERDEVICEREMOVED: {
                SDL_GameController *c =
                    SDL_GameControllerFromInstanceID(ev.cdevice.which);
                if (c) SDL_GameControllerClose(c);
                break;
            }
            case SDL_CONTROLLERBUTTONUP:
                if (ev.cbutton.button == SDL_CONTROLLER_BUTTON_GUIDE) guide_down = 0;
                else if (ev.cbutton.button == SDL_CONTROLLER_BUTTON_BACK) back_down = 0;
                else if (ev.cbutton.button == SDL_CONTROLLER_BUTTON_START) start_down = 0;
                break;
            case SDL_CONTROLLERBUTTONDOWN:
                if (ev.cbutton.button == SDL_CONTROLLER_BUTTON_GUIDE) guide_down = 1;
                else if (ev.cbutton.button == SDL_CONTROLLER_BUTTON_BACK) back_down = 1;
                else if (ev.cbutton.button == SDL_CONTROLLER_BUTTON_START) start_down = 1;
                if (start_down && (guide_down || back_down)) {
                    a->quit = 1;
                    break;
                }
                act = pad_action(ev.cbutton.button);
                u->menu_x = u->w / 3;
                u->menu_y = u->h / 4;
                break;
            case SDL_KEYDOWN:
                act = key_action(u, ev.key.keysym.sym, ev.key.keysym.mod);
                u->menu_x = u->w / 3;
                u->menu_y = u->h / 4;
                /* Enter in the search box keeps the results and leaves it. */
                if (a->search_focus && act == TC_ACT_SELECT) {
                    a->search_focus = 0;
                    act = TC_ACT_NONE;
                    redraw = 1;
                }
                break;
            case SDL_TEXTINPUT:
                tc_app_type(a, ev.text.text);
                redraw = 1;
                break;
            case SDL_MOUSEBUTTONDOWN:
                down = 1;
                dragged = 0;
                press_x = ev.button.x;
                press_y = drag_y = ev.button.y;
                pressed_at = ev.button.timestamp;
                drag = region_at(u, press_x, press_y);
                break;
            case SDL_MOUSEMOTION:
                if (down && drag && !a->menu_open && !a->why_open) {
                    int rows = (drag_y - ev.motion.y) / drag->row_h;
                    if (rows) {
                        scroll(drag, rows);
                        drag_y -= rows * drag->row_h;
                        dragged = 1;
                        redraw = 1;
                    }
                }
                break;
            case SDL_MOUSEBUTTONUP:
                if (down && !dragged) {
                    int held = ev.button.timestamp - pressed_at >= 500u;
                    click(u, press_x, press_y,
                          ev.button.button == SDL_BUTTON_RIGHT || held,
                          ev.button.clicks == 2);
                    redraw = 1;
                }
                down = 0;
                break;
            case SDL_MOUSEWHEEL: {
                int mx, my;
                SDL_GetMouseState(&mx, &my);
                scroll(region_at(u, mx, my), -3L * ev.wheel.y);
                redraw = 1;
                break;
            }
            case SDL_WINDOWEVENT:
                if (ev.window.event == SDL_WINDOWEVENT_SIZE_CHANGED &&
                    set_size(u, ev.window.data1, ev.window.data2))
                    resized = 1;
                redraw = 1;
                break;
            default: break;
            }
            if (act != TC_ACT_NONE) {
                tc_app_do(a, act, 0);
                redraw = 1;
            }
            if (a->search_focus && !SDL_IsTextInputActive()) SDL_StartTextInput();
            if (!a->search_focus && SDL_IsTextInputActive()) SDL_StopTextInput();
        } while (!a->quit && SDL_PollEvent(&ev));
    }
    if (texture) SDL_DestroyTexture(texture);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
#else
static int run_window(ui *u) {
    static const tc_action map[] = {
        TC_ACT_NONE, TC_ACT_UP, TC_ACT_DOWN, TC_ACT_TAB_NEXT, TC_ACT_TAB_PREV,
        TC_ACT_SELECT, TC_ACT_TOGGLE, TC_ACT_NEXT, TC_ACT_PREV, TC_ACT_STOP,
        TC_ACT_MOOD_TAB, TC_ACT_BACK, TC_ACT_LEFT, TC_ACT_RIGHT, TC_ACT_QUEUE,
        TC_ACT_RATE
    };
    tc_framebuffer *out = tc_framebuffer_open();
    tc_fb_action key;
    int redraw = 1;
    if (!out) {
        fprintf(stderr, "%s: cannot open framebuffer or input devices\n", TC_TPD_NAME);
        return 1;
    }
    (void)hit_at;
    while (!u->app.quit) {
        if (redraw) {
            draw(u);
            tc_framebuffer_present(out, u->fb, u->w, u->h);
            redraw = 0;
        }
        if (!tc_framebuffer_wait(out, &key)) break;
        if (key != TC_FB_NONE) {
            tc_app_do(&u->app, map[key], 0);
            redraw = 1;
        } else {
            redraw = tc_app_poll(&u->app);
        }
    }
    tc_framebuffer_close(out);
    return 0;
}
#endif

int tc_ui_run(const tc_ui_opts *opts) {
    static ui u; /* several kilobytes of hit boxes; too big for some stacks */
    int w = opts->width > 0 ? opts->width : 960;
    int h = opts->height > 0 ? opts->height : 600;
    int live = !opts->screenshot_path && !opts->headless;
    int rc = 0;

    memset(&u, 0, sizeof(u));
    tc_app_init(&u.app, w, h, opts->library_path, opts->socket_path, live);
    lv_init();
    u.disp = lv_display_create(w, h);
    lv_display_set_flush_cb(u.disp, flush);
    /* Montserrat, then DejaVu for accents, Greek, Cyrillic and Hebrew. */
    u.hebrew = lv_font_dejavu_16_persian_hebrew;
    u.ext = tc_font_ext;
    u.ext.fallback = &u.hebrew;
    u.font = lv_font_montserrat_14;
    u.font.fallback = &u.ext;
    if (!set_size(&u, w, h)) {
        rc = 1;
    } else {
        (void)tc_app_connect(&u.app, 1);
        (void)tc_app_poll(&u.app);
        if (opts->screenshot_path) {
            draw(&u);
            if (tc_ui_save_bmp(opts->screenshot_path, u.fb, u.w, u.h) != TC_OK) {
                fprintf(stderr, "%s: cannot save %s\n", TC_TPD_NAME,
                        opts->screenshot_path);
                rc = 1;
            }
        } else if (live) {
            rc = run_window(&u);
        }
    }
    lv_deinit();
    free(u.fb);
    tc_app_free(&u.app);
    return rc;
}
