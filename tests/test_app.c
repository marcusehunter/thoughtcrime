/* SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 */
/* The player's behaviour without a window or a daemon. */
#include "platform/tc_platform.h"
#include "ui/tc_app.h"

#include <stdio.h>
#include <string.h>

#define CHECK(cond, msg)                                                  \
    do {                                                                  \
        if (!(cond)) {                                                    \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, msg); \
            failures++;                                                   \
        }                                                                 \
    } while (0)

/* Two genres, one artist and album in each, one track in each. */
static int write_library(const char *path) {
    static const char *const genres[2] = { "Jazz", "Rock" };
    static const char *const titles[2] = { "so what", "paranoid" };
    tc_library_builder b;
    uint32_t i, gid, arid, alid;
    int ok = tc_lib_builder_init(&b) == TC_OK;
    for (i = 0; ok && i < 2; i++) {
        tc_genre_rec g;
        tc_artist_rec ar;
        tc_album_rec al;
        tc_track_rec t;
        memset(&g, 0, sizeof(g));
        memset(&ar, 0, sizeof(ar));
        memset(&al, 0, sizeof(al));
        memset(&t, 0, sizeof(t));
        (void)tc_lib_builder_intern(&b, genres[i], &g.name_str);
        (void)tc_lib_builder_add_genre(&b, &g, &gid);
        ar.genre_id = gid;
        (void)tc_lib_builder_add_artist(&b, &ar, &arid);
        al.genre_id = gid;
        al.artist_id = arid;
        (void)tc_lib_builder_add_album(&b, &al, &alid);
        t.track_id = i + 1u;
        t.genre_id = gid;
        t.artist_id = arid;
        t.album_id = alid;
        (void)tc_lib_builder_intern(&b, titles[i], &t.search_str);
        ok = tc_lib_builder_add_track(&b, &t) == TC_OK;
    }
    ok = ok && tc_lib_builder_write_file(&b, path) == TC_OK;
    tc_lib_builder_free(&b);
    return ok;
}

int test_app_all(void) {
    int failures = 0;
    static tc_app a;
    const char *path = "./_tc_app_test.tclib";

    CHECK(write_library(path), "write library");
    tc_app_init(&a, 640, 480, path, "./_tc_app_no_daemon.sock", 0);
    CHECK(a.has_lib && a.model.visible_count == 2, "lists all tracks");

    /* One column at a time: A on a genre filters and moves right. */
    tc_app_do(&a, TC_ACT_PANE, TC_PANE_GENRE);
    tc_app_do(&a, TC_ACT_DOWN, 0);
    tc_app_do(&a, TC_ACT_SELECT, 0);
    CHECK(a.model.active_pane == TC_PANE_ARTIST, "moves to artists");
    CHECK(a.model.visible_count == 1 && a.column_count[1] == 1, "genre filters");
    CHECK(strcmp(tc_app_column_name(&a, 0, 1), "Jazz") == 0, "genre name");
    tc_app_do(&a, TC_ACT_ROW, TC_ROW(TC_PANE_GENRE, 0));
    CHECK(a.model.visible_count == 2, "All clears the filter");

    tc_app_do(&a, TC_ACT_SEARCH, 0);
    tc_app_type(&a, "para");
    CHECK(a.model.visible_count == 1, "search as you type");
    tc_app_do(&a, TC_ACT_ERASE, 0);
    CHECK(strcmp(a.model.search_query, "par") == 0, "erase one character");
    tc_app_do(&a, TC_ACT_BACK, 0);
    CHECK(a.model.visible_count == 2 && !a.search_focus, "back clears search");

    tc_app_do(&a, TC_ACT_MENU, 0);
    CHECK(a.menu_open, "menu on a track");
    tc_app_do(&a, TC_ACT_BACK, 0);
    CHECK(!a.menu_open && !a.quit, "back closes the menu first");
    tc_app_free(&a);
    (void)remove(path);
    return failures;
}
