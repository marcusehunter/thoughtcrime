/* SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 */
#include "ui/tc_model.h"

#include "common/tc_text.h"

#include <stdlib.h>
#include <string.h>

tc_layout_mode tc_model_layout_for_size(int w, int h) {
    if (w <= 480 || h <= 340) return TC_LAYOUT_COMPACT;
    if (w <= 680 || h <= 500) return TC_LAYOUT_HANDHELD;
    return TC_LAYOUT_DESKTOP;
}

static uint32_t calc_visible_rows(tc_layout_mode mode, int h) {
    int chrome = (mode == TC_LAYOUT_DESKTOP) ? 260 : 128;
    int row_h = (mode == TC_LAYOUT_COMPACT) ? 18 : 20;
    int avail = h - chrome;
    if (avail < row_h) return 1u;
    return (uint32_t)(avail / row_h);
}

void tc_model_init(tc_ui_model *m, int w, int h) {
    if (m == NULL) return;
    memset(m, 0, sizeof(*m));
    m->active_tab = TC_TAB_LIBRARY;
    m->active_pane = TC_PANE_TRACK;
    m->filter_genre = TC_UI_NO_FILTER;
    m->filter_artist = TC_UI_NO_FILTER;
    m->filter_album = TC_UI_NO_FILTER;
    tc_model_resize(m, w, h);
}

void tc_model_free(tc_ui_model *m) {
    if (m == NULL) return;
    free(m->visible_tracks);
    memset(m, 0, sizeof(*m));
}

void tc_model_resize(tc_ui_model *m, int w, int h) {
    if (m == NULL) return;
    m->win_w = (w > 0) ? w : 960;
    m->win_h = (h > 0) ? h : 600;
    m->layout = tc_model_layout_for_size(m->win_w, m->win_h);
    m->visible_rows = calc_visible_rows(m->layout, m->win_h);
}

void tc_model_set_search(tc_ui_model *m, const char *query) {
    size_t len;
    if (m == NULL) return;
    if (query == NULL) query = "";
    len = strlen(query);
    if (len >= sizeof(m->search_query)) len = sizeof(m->search_query) - 1u;
    memcpy(m->search_query, query, len);
    m->search_query[len] = '\0';
    tc_search_fold(m->search_query, m->search_folded, sizeof(m->search_folded));
}

void tc_model_set_filter(tc_ui_model *m, uint32_t genre_id,
                         uint32_t artist_id, uint32_t album_id) {
    if (m == NULL) return;
    m->filter_genre = genre_id;
    m->filter_artist = artist_id;
    m->filter_album = album_id;
}

static int split_words(char *buf, char **words, int max_words) {
    int n = 0;
    char *p = buf;
    while (*p != '\0' && n < max_words) {
        while (*p == ' ' || *p == '\t') p++;
        if (*p == '\0') break;
        words[n++] = p;
        while (*p != '\0' && *p != ' ' && *p != '\t') p++;
        if (*p != '\0') *p++ = '\0';
    }
    return n;
}

static int match_all_words(const char *haystack, char **words, int nwords) {
    int i;
    for (i = 0; i < nwords; i++) {
        if (strstr(haystack, words[i]) == NULL) return 0;
    }
    return 1;
}

tc_status tc_model_refilter(tc_ui_model *m, const tc_library *lib) {
    char qcopy[TC_SEARCH_MAX];
    char *words[16];
    int nwords = 0;
    uint32_t i;

    if (m == NULL) return TC_ERR_INVALID;
    m->visible_count = 0;
    m->scroll_offset = 0;
    m->selected_row = 0;
    if (lib == NULL || lib->track_count == 0) return TC_OK;

    if (m->visible_cap < lib->track_count) {
        uint32_t *next = (uint32_t *)realloc(
            m->visible_tracks, (size_t)lib->track_count * sizeof(uint32_t));
        if (next == NULL) return TC_ERR_NO_MEMORY;
        m->visible_tracks = next;
        m->visible_cap = lib->track_count;
    }

    memcpy(qcopy, m->search_folded, sizeof(qcopy));
    nwords = split_words(qcopy, words, 16);

    for (i = 0; i < lib->track_count; i++) {
        tc_track_rec tr;
        if (tc_library_get_track(lib, i, &tr) != TC_OK) continue;
        if (m->filter_genre != TC_UI_NO_FILTER && tr.genre_id != m->filter_genre) continue;
        if (m->filter_artist != TC_UI_NO_FILTER && tr.artist_id != m->filter_artist) continue;
        if (m->filter_album != TC_UI_NO_FILTER && tr.album_id != m->filter_album) continue;
        if (nwords > 0) {
            const char *hay = tc_library_str(lib, tr.search_str);
            if (!match_all_words(hay, words, nwords)) continue;
        }
        m->visible_tracks[m->visible_count++] = i;
    }
    return TC_OK;
}

void tc_model_tab_next(tc_ui_model *m) {
    if (m == NULL) return;
    m->active_tab = (tc_tab)(((int)m->active_tab + 1) % (int)TC_TAB_COUNT);
}

void tc_model_tab_prev(tc_ui_model *m) {
    if (m == NULL) return;
    m->active_tab = (tc_tab)(((int)m->active_tab + (int)TC_TAB_COUNT - 1) % (int)TC_TAB_COUNT);
}

void tc_model_move_selection(tc_ui_model *m, int delta) {
    int64_t next;
    if (m == NULL || m->visible_count == 0) return;
    next = (int64_t)m->selected_row + (int64_t)delta;
    if (next < 0) next = 0;
    if (next >= (int64_t)m->visible_count) next = (int64_t)m->visible_count - 1;
    m->selected_row = (uint32_t)next;

    if (m->selected_row < m->scroll_offset) {
        m->scroll_offset = m->selected_row;
    } else if (m->selected_row >= m->scroll_offset + m->visible_rows) {
        m->scroll_offset = m->selected_row - m->visible_rows + 1u;
    }
}

void tc_model_scroll_by(tc_ui_model *m, int delta) {
    int64_t max_off, next;
    if (m == NULL || m->visible_count <= m->visible_rows) {
        if (m) m->scroll_offset = 0;
        return;
    }
    max_off = (int64_t)(m->visible_count - m->visible_rows);
    next = (int64_t)m->scroll_offset + (int64_t)delta;
    if (next < 0) next = 0;
    if (next > max_off) next = max_off;
    m->scroll_offset = (uint32_t)next;
}

void tc_model_pane_next(tc_ui_model *m) {
    if (m == NULL) return;
    if ((int)m->active_pane < (int)TC_PANE_TRACK) {
        m->active_pane = (tc_lib_pane)((int)m->active_pane + 1);
    }
}

void tc_model_pane_prev(tc_ui_model *m) {
    if (m == NULL) return;
    if ((int)m->active_pane > (int)TC_PANE_GENRE) {
        m->active_pane = (tc_lib_pane)((int)m->active_pane - 1);
    }
}

uint32_t tc_model_selected_track(const tc_ui_model *m) {
    if (m == NULL || m->selected_row >= m->visible_count) {
        return TC_UI_NO_FILTER;
    }
    return m->visible_tracks[m->selected_row];
}
