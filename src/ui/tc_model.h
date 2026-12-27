/* SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 */
#ifndef TC_MODEL_H
#define TC_MODEL_H

/*
 * Pure C11 UI view model for tpd.
 *
 * - Virtualized filtering & multi-word search over tc_library (NO LVGL object
 *   per track; only visible rows are materialized).
 * - Responsive layout modes: desktop, handheld (640x480), compact (480x320).
 * - Keyboard/gamepad navigation state (L1/R1 tabs, A open/play, B back,
 *   X queue, Y rate, Start pause, Select mood).
 * - Zero OS or LVGL dependencies.
 */

#include "common/tc_library.h"

#include <stddef.h>
#include <stdint.h>

typedef enum tc_tab {
    TC_TAB_LIBRARY = 0,
    TC_TAB_TIME    = 1,
    TC_TAB_MOOD    = 2,
    TC_TAB_QUEUE   = 3,
    TC_TAB_COUNT   = 4
} tc_tab;

typedef enum tc_layout_mode {
    TC_LAYOUT_DESKTOP  = 0, /* >= 800 px wide: 3 columns + track list */
    TC_LAYOUT_HANDHELD = 1, /* <= 640x480: one column at a time */
    TC_LAYOUT_COMPACT  = 2  /* <= 480x320: dense single column */
} tc_layout_mode;

typedef enum tc_lib_pane {
    TC_PANE_GENRE  = 0,
    TC_PANE_ARTIST = 1,
    TC_PANE_ALBUM  = 2,
    TC_PANE_TRACK  = 3
} tc_lib_pane;

#define TC_UI_NO_FILTER UINT32_MAX
#define TC_SEARCH_MAX   128

typedef struct tc_ui_model {
    tc_tab active_tab;
    tc_layout_mode layout;
    tc_lib_pane active_pane; /* used on handheld/compact and keyboard focus */
    int win_w;
    int win_h;

    uint32_t filter_genre;
    uint32_t filter_artist;
    uint32_t filter_album;
    char search_query[TC_SEARCH_MAX];
    char search_folded[TC_SEARCH_MAX];

    /* Filtered track indices (into tc_library). */
    uint32_t *visible_tracks;
    uint32_t visible_count;
    uint32_t visible_cap;

    uint32_t scroll_offset;
    uint32_t selected_row;
    uint32_t visible_rows;

    int show_why;
    int show_ctx_menu;
} tc_ui_model;

tc_layout_mode tc_model_layout_for_size(int w, int h);
void tc_model_init(tc_ui_model *m, int w, int h);
void tc_model_free(tc_ui_model *m);
void tc_model_resize(tc_ui_model *m, int w, int h);

void tc_model_set_search(tc_ui_model *m, const char *query);
void tc_model_set_filter(tc_ui_model *m, uint32_t genre_id,
                         uint32_t artist_id, uint32_t album_id);

/* Rebuilds visible_tracks array using current filters + multi-word search. */
tc_status tc_model_refilter(tc_ui_model *m, const tc_library *lib);

/* Scroll/navigation helpers (keyboard + gamepad). */
void tc_model_tab_next(tc_ui_model *m);
void tc_model_tab_prev(tc_ui_model *m);
void tc_model_move_selection(tc_ui_model *m, int delta);
void tc_model_scroll_by(tc_ui_model *m, int delta);
void tc_model_pane_next(tc_ui_model *m);
void tc_model_pane_prev(tc_ui_model *m);

/* Returns library track index for currently selected row, or TC_UI_NO_FILTER. */
uint32_t tc_model_selected_track(const tc_ui_model *m);

#endif /* TC_MODEL_H */
