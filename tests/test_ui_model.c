/* SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 */
#include "common/tc_library.h"
#include "common/tc_text.h"
#include "platform/tc_platform.h"
#include "ui/tc_model.h"
#include "ui/tc_theme.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(cond, msg)                                                 \
    do {                                                                 \
        if (!(cond)) {                                                   \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, msg);\
            failures++;                                                  \
        }                                                                \
    } while (0)

int test_ui_model_all(void) {
    int failures = 0;
    tc_ui_model m;
    tc_library_builder b;
    tc_library lib;
    uint32_t gid = 0, aid = 0, alid = 0, i;
    uint32_t s_title, s_artist, s_path, s_search;
    uint64_t t0 = 0, t1 = 0;

    /* 1. Responsive layout breakpoints. */
    CHECK(tc_model_layout_for_size(1280, 720) == TC_LAYOUT_DESKTOP, "desktop layout");
    CHECK(tc_model_layout_for_size(640, 480) == TC_LAYOUT_HANDHELD, "640x480 handheld");
    CHECK(tc_model_layout_for_size(480, 320) == TC_LAYOUT_COMPACT, "480x320 compact");

    /* 2. Keyboard/gamepad navigation. */
    tc_model_init(&m, 960, 600);
    CHECK(m.active_tab == TC_TAB_LIBRARY, "starts on Library tab");
    tc_model_tab_next(&m);
    CHECK(m.active_tab == TC_TAB_TIME, "R1 -> Time");
    tc_model_tab_prev(&m);
    CHECK(m.active_tab == TC_TAB_LIBRARY, "L1 -> Library");

    /* 3. Two-tone bevel software draw sanity check. */
    {
        uint32_t fb[16 * 16];
        memset(fb, 0, sizeof(fb));
        tc_theme_draw_bevel_xrgb(fb, 16, 16, 2, 2, 10, 10, TC_COL_CONTROL, 0);
        CHECK((fb[2 * 16 + 2] & 0x00FFFFFFu) == TC_COL_BEVEL_LIGHT, "top-left bevel light");
        CHECK((fb[11 * 16 + 11] & 0x00FFFFFFu) == TC_COL_BEVEL_DARK, "bottom-right bevel dark");
        tc_theme_draw_bevel_xrgb(fb, 16, 16, 2, 2, 10, 10, TC_COL_CONTROL, 1);
        CHECK((fb[2 * 16 + 2] & 0x00FFFFFFu) == TC_COL_BEVEL_DARK, "pressed swaps bevel dark");
    }

    /* 4. 50,000-track virtualized refilter + multi-word search benchmark. */
    CHECK(tc_lib_builder_init(&b) == TC_OK, "builder init");
    {
        tc_genre_rec g = {0, 0, 50000u};
        tc_artist_rec ar = {0, 0, 0, 50000u, 1u};
        tc_album_rec al = {0, 0, 0, 0, 2026u, 50000u, 0.0f, 0.0f};
        (void)tc_lib_builder_intern(&b, "Synth", &g.name_str);
        (void)tc_lib_builder_intern(&b, "synth", &g.search_str);
        (void)tc_lib_builder_add_genre(&b, &g, &gid);
        (void)tc_lib_builder_intern(&b, "Artist", &ar.name_str);
        (void)tc_lib_builder_intern(&b, "artist", &ar.search_str);
        (void)tc_lib_builder_add_artist(&b, &ar, &aid);
        (void)tc_lib_builder_intern(&b, "Album", &al.title_str);
        (void)tc_lib_builder_intern(&b, "album", &al.search_str);
        (void)tc_lib_builder_add_album(&b, &al, &alid);
    }
    (void)tc_lib_builder_intern(&b, "Signal", &s_title);
    (void)tc_lib_builder_intern(&b, "Artist", &s_artist);
    (void)tc_lib_builder_intern(&b, "/m/t.wav", &s_path);
    (void)tc_lib_builder_intern(&b, "signal artist album synth", &s_search);
    for (i = 0; i < 50000u; i++) {
        tc_track_rec tr;
        memset(&tr, 0, sizeof(tr));
        tr.track_id = (uint64_t)i + 1u;
        tr.title_str = s_title;
        tr.artist_str = s_artist;
        tr.path_str = s_path;
        tr.search_str = s_search;
        tr.genre_id = gid;
        tr.artist_id = aid;
        tr.album_id = alid;
        (void)tc_lib_builder_add_track(&b, &tr);
    }
    CHECK(tc_dir_ensure("./_tc_ui_tmp") == TC_OK, "mkdir ui tmp");
    CHECK(tc_lib_builder_write_file(&b, "./_tc_ui_tmp/lib50k.tclib") == TC_OK, "write 50k tclib");
    tc_lib_builder_free(&b);

    CHECK(tc_library_open_file("./_tc_ui_tmp/lib50k.tclib", &lib) == TC_OK, "open 50k tclib");
    tc_model_set_search(&m, "synth signal");
    (void)tc_monotonic_ns(&t0);
    CHECK(tc_model_refilter(&m, &lib) == TC_OK, "refilter 50k");
    (void)tc_monotonic_ns(&t1);
    CHECK(m.visible_count == 50000u, "50k search matches all");
    tc_model_scroll_by(&m, 25000);
    tc_model_move_selection(&m, 49999);
    CHECK(m.selected_row == 49999u, "scroll to end of 50k");
    printf("50k UI refilter + search: %.2f ms\n", (double)(t1 - t0) / 1000000.0);

    tc_library_close(&lib);
    tc_model_free(&m);
    (void)remove("./_tc_ui_tmp/lib50k.tclib");
    (void)remove("./_tc_ui_tmp");
    return failures;
}
