/* SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 */
#ifndef TC_APP_H
#define TC_APP_H

/*
 * tpd's state and behaviour: what the daemon says, what the library holds and
 * what each action does. No LVGL or SDL here; tc_ui.c draws it and turns
 * input into tc_action values.
 */

#include "common/tc_config.h"
#include "common/tc_library.h"
#include "ui/tc_client.h"
#include "ui/tc_model.h"

#define TC_APP_QUEUE_MAX 256
#define TC_APP_BLOCKS    12
#define TC_APP_MENU      9

typedef enum tc_action {
    TC_ACT_NONE,
    /* Keys and buttons. */
    TC_ACT_UP, TC_ACT_DOWN, TC_ACT_PAGE_UP, TC_ACT_PAGE_DOWN,
    TC_ACT_LEFT, TC_ACT_RIGHT, TC_ACT_SELECT, TC_ACT_BACK,
    TC_ACT_QUEUE, TC_ACT_RATE, TC_ACT_MENU, TC_ACT_WHY, TC_ACT_SEARCH,
    TC_ACT_ERASE, TC_ACT_TAB_NEXT, TC_ACT_TAB_PREV, TC_ACT_MOOD_TAB,
    TC_ACT_TOGGLE, TC_ACT_NEXT, TC_ACT_PREV, TC_ACT_STOP,
    TC_ACT_SHUFFLE, TC_ACT_REPEAT, TC_ACT_LIFT, TC_ACT_PRIVATE,
    TC_ACT_VOL_UP, TC_ACT_VOL_DOWN, TC_ACT_SEEK_BACK, TC_ACT_SEEK_FWD,
    TC_ACT_QUIT_ALL,
    /* Pointer only; arg says which. */
    TC_ACT_TAB,          /* tc_tab */
    TC_ACT_ROW,          /* TC_ROW(pane, row) */
    TC_ACT_VOLUME,       /* 0..100 */
    TC_ACT_SEEK,         /* 0..1000 of the track */
    TC_ACT_MENU_ITEM,    /* 0..TC_APP_MENU-1 */
    TC_ACT_BLOCK,        /* time block */
    TC_ACT_PAD,          /* TC_PAD(x, y), each 0..1000 */
    TC_ACT_POINT,        /* named mood point */
    TC_ACT_MOOD_CLEAR,
    TC_ACT_FOCUS,        /* +1 or -1 step of 0.5 */
    TC_ACT_QUEUE_REMOVE, /* remove selected entry from queue */
    TC_ACT_QUEUE_CLEAR,
    TC_ACT_PANE          /* library column on small screens */
} tc_action;

#define TC_PANE_QUEUE 4
#define TC_ROW(pane, row) ((long)(row) * 8 + (pane))
#define TC_PAD(x, y)      ((long)(x) * 2048 + (y))

/* A scrolled list: selection, first visible row and rows on screen. */
typedef struct tc_list {
    uint32_t sel, top, rows;
} tc_list;

typedef struct tc_status_view {
    int connected;
    char state[8];
    uint32_t idx;
    uint64_t pos_ms;
    int volume;
    char shuffle[8];
    char repeat[8];
    int lift;
    double focus;
    int private_mode;
    int mood_set;
    double mood_e, mood_b;
} tc_status_view;

typedef struct tc_app {
    tc_ui_model model;
    tc_library lib;
    int has_lib;
    tc_client client;
    char socket[1280];
    int may_spawn;           /* off for screenshots and headless runs */
    tc_status_view st;
    tc_config moods;

    /* Genre, artist and album columns. Row 0 is "All". */
    uint32_t *column[3];
    uint32_t column_count[3];
    tc_list list[3];
    tc_list tracks;          /* over model.visible_tracks */
    tc_list queue_list;
    uint32_t queue[TC_APP_QUEUE_MAX];
    uint32_t queue_count;

    int block;               /* selected time block */
    char top[512];           /* last TOP reply */
    char why[1024];          /* last WHY reply */
    double pad_e, pad_b;     /* keyboard/gamepad cursor on the mood pad */

    /* Stars by track, so a redraw does not ask the daemon again. */
    uint32_t rating_key[64];
    uint8_t rating_stars[64];

    int search_focus;
    int why_open;
    int menu_open;
    int menu_sel;
    uint32_t menu_track;
    char note[96];           /* last error, shown in the transport bar */
    int quit;
} tc_app;

/* library_path may be NULL for the scanner's current library. */
void tc_app_init(tc_app *a, int w, int h, const char *library_path,
                 const char *socket_path, int may_spawn);
void tc_app_free(tc_app *a);
/* Connects, starting the daemon first when spawn is set and allowed. */
int tc_app_connect(tc_app *a, int spawn);
/* Reads STATUS; returns 1 when anything shown has changed. */
int tc_app_poll(tc_app *a);
void tc_app_do(tc_app *a, tc_action act, long arg);
/* Typed text, for the search box. */
void tc_app_type(tc_app *a, const char *utf8);
/* The row as text; rating is filled for track rows, else 0. */
const char *tc_app_column_name(const tc_app *a, int pane, uint32_t row);
int tc_app_rating(tc_app *a, uint32_t track_idx);
const char *tc_app_menu_label(int item);

#endif
