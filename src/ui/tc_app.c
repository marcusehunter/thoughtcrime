/* SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 */
#include "ui/tc_app.h"

#include "common/tc_smart.h"
#include "common/tc_version.h"
#include "platform/tc_platform.h"
#ifdef TC_ANDROID_BRIDGE
#include "platform/tc_android_bridge.h"
#endif

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *const menu_labels[TC_APP_MENU] = {
    "Play", "Add to queue", "Rate 1", "Rate 2", "Rate 3", "Rate 4", "Rate 5",
    "Not today", "Never"
};

const char *tc_app_menu_label(int item) {
    return item >= 0 && item < TC_APP_MENU ? menu_labels[item] : "";
}

/* ---- daemon ------------------------------------------------------------ */

#ifndef TC_ANDROID_BRIDGE
static void spawn_daemon(const char *socket_path) {
    char moth[1280], state[1024], log[1280];
    const char *argv[4];
    int have_log = 0;
    tc_sibling_program(TC_MOTH_NAME, moth, sizeof(moth));
    argv[0] = moth;
    argv[1] = "--socket";
    argv[2] = socket_path;
    argv[3] = NULL;
    if (tc_state_dir(state, sizeof(state)) == TC_OK &&
        tc_dir_ensure(state) == TC_OK) {
        int n = snprintf(log, sizeof(log), "%s/moth.log", state);
        have_log = n > 0 && (size_t)n < sizeof(log);
    }
    (void)tc_spawn_detached(argv, have_log ? log : NULL);
}
#endif

int tc_app_connect(tc_app *a, int spawn) {
#ifdef TC_ANDROID_BRIDGE
    /* The service owns the daemon core; commands are posted to it. */
    (void)spawn;
    a->st.connected = 1;
    return 1;
#else
    int i;
    if (a->client.fd >= 0) return 1;
    if (tc_client_connect(&a->client, a->socket) != TC_OK) {
        if (!spawn || !a->may_spawn) return 0;
        spawn_daemon(a->socket);
        for (i = 0; i < 100; i++) {
            tc_sleep_ms(50);
            if (tc_client_connect(&a->client, a->socket) == TC_OK) break;
        }
        if (a->client.fd < 0) {
            snprintf(a->note, sizeof(a->note), "Cannot start %s; see moth.log",
                     TC_MOTH_NAME);
            return 0;
        }
    }
    a->st.connected = 1;
    return 1;
#endif
}

/* Sends one command. Keeps the daemon's error text for the transport bar. */
static int ask(tc_app *a, const char *line, char *reply, size_t cap) {
#ifdef TC_ANDROID_BRIDGE
    (void)a;
    tc_android_ui_command(line);
    if (cap) reply[0] = '\0';
    return 1;
#else
    if (a->client.fd < 0) return 0;
    if (tc_client_cmd(&a->client, line, reply, cap) != TC_OK) {
        tc_client_close(&a->client);
        a->st.connected = 0;
        return 0;
    }
    if (strncmp(reply, "ERR\t", 4) == 0) {
        const char *msg = strchr(reply + 4, '\t');
        snprintf(a->note, sizeof(a->note), "%.*s",
                 (int)strcspn(msg ? msg + 1 : reply + 4, "\n"),
                 msg ? msg + 1 : reply + 4);
        return 0;
    }
    return 1;
#endif
}

/* A command the user asked for: starts the daemon if it is gone. */
static void command(tc_app *a, const char *line) {
    char reply[256];
    a->note[0] = '\0';
    if (tc_app_connect(a, 1)) (void)ask(a, line, reply, sizeof(reply));
}

static void commandf(tc_app *a, const char *verb, unsigned long long value) {
    char line[64];
    snprintf(line, sizeof(line), "%s\t%llu", verb, value);
    command(a, line);
}

static void parse_status(tc_status_view *st, const char *reply) {
    char copy[256];
    char *f[11];
    char *p = copy;
    int n = 0;
    snprintf(copy, sizeof(copy), "%.*s", (int)strcspn(reply, "\n"), reply);
    while (n < 11) {
        char *tab = strchr(p, '\t');
        f[n++] = p;
        if (!tab) break;
        *tab = '\0';
        p = tab + 1;
    }
    if (n < 10 || strcmp(f[0], "OK") != 0) return;
    snprintf(st->state, sizeof(st->state), "%.7s", f[1]);
    st->idx = (uint32_t)strtoul(f[2], NULL, 10);
    st->pos_ms = strtoull(f[3], NULL, 10);
    {
        long vol = strtol(f[4], NULL, 10);
        char *end = NULL;
        double focus = strtod(f[8], &end);
        long priv = strtol(f[9], NULL, 10);
        st->volume = (vol < 0) ? 0 : (vol > 100) ? 100 : (int)vol;
        st->focus = (end != f[8] && *end == '\0' && isfinite(focus) &&
                     focus >= 0.5 && focus <= 5.0) ? focus : 2.0;
        st->private_mode = (priv != 0);
    }
    snprintf(st->shuffle, sizeof(st->shuffle), "%.7s", f[5]);
    snprintf(st->repeat, sizeof(st->repeat), "%.7s", f[6]);
    st->lift = strcmp(f[7], "lift") == 0;
}

static void read_queue(tc_app *a) {
    static char reply[8192];
    const char *p;
    a->queue_count = 0;
    if (!ask(a, "QUEUE\tlist", reply, sizeof(reply))) return;
    p = strchr(reply, '\n');
    while (p && p[1] >= '0' && p[1] <= '9' && a->queue_count < TC_APP_QUEUE_MAX) {
        a->queue[a->queue_count++] = (uint32_t)strtoul(p + 1, NULL, 10);
        p = strchr(p + 1, '\n');
    }
    if (a->queue_list.sel >= a->queue_count) a->queue_list.sel = 0;
}

static void read_top(tc_app *a) {
    char line[32];
    snprintf(line, sizeof(line), "TOP\t%d", a->block);
    if (!ask(a, line, a->top, sizeof(a->top))) a->top[0] = '\0';
}

int tc_app_poll(tc_app *a) {
    tc_status_view before = a->st;
    char reply[256];
    if (!tc_app_connect(a, 0)) {
        memset(&a->st, 0, sizeof(a->st));
    } else if (ask(a, "STATUS", reply, sizeof(reply))) {
        parse_status(&a->st, reply);
        if (ask(a, "MOOD", reply, sizeof(reply)) &&
            sscanf(reply, "OK\t%d\t%lf\t%lf", &a->st.mood_set, &a->st.mood_e,
                   &a->st.mood_b) != 3)
            a->st.mood_set = 0;
        if (a->model.active_tab == TC_TAB_QUEUE) read_queue(a);
    }
    /* Whole seconds are all the screen shows. */
    before.pos_ms /= 1000u;
    return before.connected != a->st.connected || before.idx != a->st.idx ||
           before.pos_ms != a->st.pos_ms / 1000u ||
           before.volume != a->st.volume || before.lift != a->st.lift ||
           before.focus != a->st.focus ||
           before.private_mode != a->st.private_mode ||
           before.mood_set != a->st.mood_set ||
           strcmp(before.state, a->st.state) != 0 ||
           strcmp(before.shuffle, a->st.shuffle) != 0 ||
           strcmp(before.repeat, a->st.repeat) != 0 ||
           a->model.active_tab == TC_TAB_QUEUE;
}

int tc_app_rating(tc_app *a, uint32_t track_idx) {
    tc_track_rec tr;
    char line[48], reply[64];
    int stars = 0;
    uint32_t slot = track_idx % 64u;
    if (a->rating_key[slot] == track_idx + 1u) return a->rating_stars[slot];
    if (!a->st.connected || a->client.fd < 0 ||
        tc_library_get_track(&a->lib, track_idx, &tr) != TC_OK) return 0;
    snprintf(line, sizeof(line), "RATE\t%llu", (unsigned long long)tr.track_id);
    if (!ask(a, line, reply, sizeof(reply)) ||
        sscanf(reply, "OK\t%d", &stars) != 1) return 0;
    if (stars < 0 || stars > 5) stars = 0;
    a->rating_key[slot] = track_idx + 1u;
    a->rating_stars[slot] = (uint8_t)stars;
    return stars;
}

/* ---- library ------------------------------------------------------------ */

const char *tc_app_column_name(const tc_app *a, int pane, uint32_t row) {
    tc_genre_rec g;
    tc_artist_rec ar;
    tc_album_rec al;
    uint32_t id;
    if (row == 0) return pane == 0 ? "All genres" :
                         pane == 1 ? "All artists" : "All albums";
    if (row > a->column_count[pane]) return "";
    id = a->column[pane][row - 1u];
    if (pane == 0 && tc_library_get_genre(&a->lib, id, &g) == TC_OK)
        return tc_library_str(&a->lib, g.name_str);
    if (pane == 1 && tc_library_get_artist(&a->lib, id, &ar) == TC_OK)
        return tc_library_str(&a->lib, ar.name_str);
    if (pane == 2 && tc_library_get_album(&a->lib, id, &al) == TC_OK)
        return tc_library_str(&a->lib, al.title_str);
    return "";
}

/* Lists what each column offers under the filters to its left. */
static void build_columns(tc_app *a) {
    uint32_t sizes[3], i;
    int pane;
    unsigned char *seen[3] = { NULL, NULL, NULL };
    if (!a->has_lib) return;
    sizes[0] = a->lib.genre_count;
    sizes[1] = a->lib.artist_count;
    sizes[2] = a->lib.album_count;
    for (pane = 0; pane < 3; pane++) {
        a->column_count[pane] = 0;
        if (!a->column[pane])
            a->column[pane] = (uint32_t *)malloc(((size_t)sizes[pane] + 1u) *
                                                 sizeof(uint32_t));
        seen[pane] = (unsigned char *)calloc((size_t)sizes[pane] + 1u, 1);
        if (!a->column[pane] || !seen[pane]) goto out;
    }
    for (i = 0; i < a->lib.track_count; i++) {
        tc_track_rec tr;
        if (tc_library_get_track(&a->lib, i, &tr) != TC_OK) continue;
        if (tr.genre_id < sizes[0]) seen[0][tr.genre_id] = 1;
        if (a->model.filter_genre != TC_UI_NO_FILTER &&
            tr.genre_id != a->model.filter_genre) continue;
        if (tr.artist_id < sizes[1]) seen[1][tr.artist_id] = 1;
        if (a->model.filter_artist != TC_UI_NO_FILTER &&
            tr.artist_id != a->model.filter_artist) continue;
        if (tr.album_id < sizes[2]) seen[2][tr.album_id] = 1;
    }
    for (pane = 0; pane < 3; pane++)
        for (i = 0; i < sizes[pane]; i++)
            if (seen[pane][i]) a->column[pane][a->column_count[pane]++] = i;
out:
    for (pane = 0; pane < 3; pane++) free(seen[pane]);
}

static void refilter(tc_app *a) {
    (void)tc_model_refilter(&a->model, a->has_lib ? &a->lib : NULL);
    a->tracks.sel = a->tracks.top = 0;
}

/* A column row was chosen: filter, and reset the columns to its right. */
static void choose(tc_app *a, int pane, uint32_t row) {
    uint32_t id = TC_UI_NO_FILTER, f[3];
    int i;
    if (row > a->column_count[pane]) return;
    if (row > 0) id = a->column[pane][row - 1u];
    f[0] = a->model.filter_genre;
    f[1] = a->model.filter_artist;
    f[2] = a->model.filter_album;
    f[pane] = id;
    for (i = pane + 1; i < 3; i++) {
        f[i] = TC_UI_NO_FILTER;
        a->list[i].sel = a->list[i].top = 0;
    }
    a->list[pane].sel = row;
    tc_model_set_filter(&a->model, f[0], f[1], f[2]);
    build_columns(a);
    refilter(a);
}

/* ---- lifetime ------------------------------------------------------------ */

void tc_app_init(tc_app *a, int w, int h, const char *library_path,
                 const char *socket_path, int may_spawn) {
    char dir[1024], path[1280];
    static const tc_mood_point points[4] = {
        { "Jolly", 0.6f, 0.7f }, { "Calm", -0.6f, 0.4f },
        { "Sad", -0.5f, -0.6f }, { "Fierce", 0.8f, -0.4f }
    };
    memset(a, 0, sizeof(*a));
    a->client.fd = -1;
    a->may_spawn = may_spawn;
    tc_model_init(&a->model, w, h);
    if (socket_path) {
        snprintf(a->socket, sizeof(a->socket), "%s", socket_path);
    } else if (tc_runtime_dir(dir, sizeof(dir)) == TC_OK) {
        (void)tc_dir_ensure(dir);
        snprintf(a->socket, sizeof(a->socket), "%s/moth.sock", dir);
    }
    if (library_path) {
        a->has_lib = tc_library_open_file(library_path, &a->lib) == TC_OK;
    } else if (tc_state_dir(dir, sizeof(dir)) == TC_OK) {
        a->has_lib = tc_library_open_current(dir, &a->lib) == TC_OK;
    }
    tc_config_defaults(&a->moods);
    if (tc_config_dir(dir, sizeof(dir)) == TC_OK) {
        int n = snprintf(path, sizeof(path), "%s/moods.conf", dir);
        if (n > 0 && (size_t)n < sizeof(path))
            (void)tc_config_load_moods(&a->moods, path, NULL, NULL, NULL);
    }
    if (a->moods.mood_point_count == 0) {
        memcpy(a->moods.mood_points, points, sizeof(points));
        a->moods.mood_point_count = 4;
    }
    build_columns(a);
    refilter(a);
}

void tc_app_free(tc_app *a) {
    int pane;
    for (pane = 0; pane < 3; pane++) free(a->column[pane]);
    tc_client_close(&a->client);
    if (a->has_lib) tc_library_close(&a->lib);
    tc_model_free(&a->model);
}

/* ---- actions ------------------------------------------------------------ */

static void move_list(tc_list *l, uint32_t count, long delta) {
    long sel = (long)l->sel + delta;
    if (count == 0) { l->sel = l->top = 0; return; }
    if (sel < 0) sel = 0;
    if (sel >= (long)count) sel = (long)count - 1;
    l->sel = (uint32_t)sel;
    if (l->sel < l->top) l->top = l->sel;
    else if (l->rows && l->sel >= l->top + l->rows) l->top = l->sel - l->rows + 1u;
}

static uint32_t list_count(const tc_app *a, int pane) {
    if (pane < 3) return a->column_count[pane] + 1u;
    return pane == TC_PANE_TRACK ? a->model.visible_count : a->queue_count;
}

static tc_list *list_of(tc_app *a, int pane) {
    if (pane < 3) return &a->list[pane];
    return pane == TC_PANE_TRACK ? &a->tracks : &a->queue_list;
}

static uint32_t selected_track(const tc_app *a) {
    if (a->model.active_tab == TC_TAB_QUEUE)
        return a->queue_list.sel < a->queue_count ?
               a->queue[a->queue_list.sel] : TC_UI_NO_FILTER;
    if (a->model.active_tab != TC_TAB_LIBRARY ||
        a->tracks.sel >= a->model.visible_count) return TC_UI_NO_FILTER;
    return a->model.visible_tracks[a->tracks.sel];
}

static void open_menu(tc_app *a) {
    a->menu_track = selected_track(a);
    a->menu_open = a->menu_track != TC_UI_NO_FILTER;
    a->menu_sel = 0;
}

static void rate(tc_app *a, uint32_t track, int stars) {
    tc_track_rec tr;
    char line[64];
    if (tc_library_get_track(&a->lib, track, &tr) != TC_OK) return;
    snprintf(line, sizeof(line), "RATE\t%llu\t%d",
             (unsigned long long)tr.track_id, stars);
    command(a, line);
    memset(a->rating_key, 0, sizeof(a->rating_key));
}

static void menu_item(tc_app *a, long item) {
    uint32_t track = a->menu_track;
    tc_track_rec tr;
    char line[64];
    a->menu_open = 0;
    if (item == 0) {
        commandf(a, "PLAY", track);
    } else if (item == 1) {
        commandf(a, "QUEUE\tadd", track);
    } else if (item >= 2 && item <= 6) {
        rate(a, track, (int)item - 1);
    } else if ((item == 7 || item == 8) &&
               tc_library_get_track(&a->lib, track, &tr) == TC_OK) {
        snprintf(line, sizeof(line), "BLOCK\ttrack\t%llu\t%s",
                 (unsigned long long)tr.track_id, item == 7 ? "today" : "never");
        command(a, line);
    }
}

static void set_tab(tc_app *a, tc_tab tab) {
    a->model.active_tab = tab;
    a->menu_open = a->why_open = a->search_focus = 0;
    if (tab == TC_TAB_QUEUE) read_queue(a);
    if (tab == TC_TAB_TIME) {
        int b0 = 0, b1 = 0;
        double w0 = 1.0, w1 = 0.0;
        int64_t now = 0;
        if (tc_wall_time_sec(&now) == TC_OK) {
            tc_smart_time_split(now, &b0, &w0, &b1, &w1);
            a->block = w1 > w0 ? b1 : b0;
        }
        read_top(a);
    }
}

static void set_mood(tc_app *a, double e, double b) {
    char line[64];
    a->pad_e = e < -1.0 ? -1.0 : e > 1.0 ? 1.0 : e;
    a->pad_b = b < -1.0 ? -1.0 : b > 1.0 ? 1.0 : b;
    snprintf(line, sizeof(line), "MOOD\t%.2f\t%.2f", a->pad_e, a->pad_b);
    command(a, line);
}

static void cycle(tc_app *a, const char *verb, const char *current,
                  const char *const *modes, int n) {
    char line[32];
    int i = 0;
    while (i < n && strcmp(modes[i], current) != 0) i++;
    snprintf(line, sizeof(line), "%s\t%s", verb, modes[(i + 1) % n]);
    command(a, line);
}

/* Up, down, left, right and A on whatever has the focus. */
static void navigate(tc_app *a, tc_action act) {
    int up = act == TC_ACT_UP, down = act == TC_ACT_DOWN;
    int left = act == TC_ACT_LEFT, right = act == TC_ACT_RIGHT;
    int page = act == TC_ACT_PAGE_UP ? -1 : act == TC_ACT_PAGE_DOWN ? 1 : 0;
    if (a->menu_open) {
        if (up && a->menu_sel > 0) a->menu_sel--;
        else if (down && a->menu_sel < TC_APP_MENU - 1) a->menu_sel++;
        else if (act == TC_ACT_SELECT) menu_item(a, a->menu_sel);
        return;
    }
    if (a->model.active_tab == TC_TAB_MOOD) {
        if (up) a->pad_e = a->pad_e > 0.9 ? 1.0 : a->pad_e + 0.1;
        else if (down) a->pad_e = a->pad_e < -0.9 ? -1.0 : a->pad_e - 0.1;
        else if (right) a->pad_b = a->pad_b > 0.9 ? 1.0 : a->pad_b + 0.1;
        else if (left) a->pad_b = a->pad_b < -0.9 ? -1.0 : a->pad_b - 0.1;
        else if (act == TC_ACT_SELECT) set_mood(a, a->pad_e, a->pad_b);
        return;
    }
    if (a->model.active_tab == TC_TAB_TIME) {
        int block = a->block + (left ? -1 : right ? 1 : up ? -6 : down ? 6 : 0);
        if (block >= 0 && block < TC_APP_BLOCKS) a->block = block;
        read_top(a);
        return;
    }
    {
        int pane = a->model.active_tab == TC_TAB_QUEUE ? TC_PANE_QUEUE
                                                       : (int)a->model.active_pane;
        tc_list *l = list_of(a, pane);
        if (left) tc_model_pane_prev(&a->model);
        else if (right) tc_model_pane_next(&a->model);
        else if (up) move_list(l, list_count(a, pane), -1);
        else if (down) move_list(l, list_count(a, pane), 1);
        else if (page) move_list(l, list_count(a, pane),
                                 page * (long)(l->rows ? l->rows : 1));
        else if (act == TC_ACT_SELECT) {
            if (pane < 3) {
                choose(a, pane, l->sel);
                tc_model_pane_next(&a->model);
            } else if (selected_track(a) != TC_UI_NO_FILTER) {
                commandf(a, "PLAY", selected_track(a));
            }
        }
    }
}

static void back(tc_app *a) {
    if (a->menu_open) a->menu_open = 0;
    else if (a->why_open) a->why_open = 0;
    else if (a->search_focus || a->model.search_query[0]) {
        a->search_focus = 0;
        tc_model_set_search(&a->model, "");
        refilter(a);
    } else if (a->model.active_tab != TC_TAB_LIBRARY) {
        set_tab(a, TC_TAB_LIBRARY);
    } else if (a->model.layout != TC_LAYOUT_DESKTOP &&
               a->model.active_pane != TC_PANE_GENRE) {
        tc_model_pane_prev(&a->model);
    } else {
        a->quit = 1; /* closes the window; the daemon keeps playing */
    }
}

void tc_app_type(tc_app *a, const char *utf8) {
    char query[TC_SEARCH_MAX];
    size_t have = strlen(a->model.search_query), more = strlen(utf8);
    if (!a->search_focus || have + more >= sizeof(query)) return;
    memcpy(query, a->model.search_query, have);
    memcpy(query + have, utf8, more + 1u);
    tc_model_set_search(&a->model, query);
    refilter(a);
}

static void erase(tc_app *a) {
    char query[TC_SEARCH_MAX];
    size_t len;
    snprintf(query, sizeof(query), "%s", a->model.search_query);
    len = strlen(query);
    if (!len) return;
    do len--; while (len && ((unsigned char)query[len] & 0xC0u) == 0x80u);
    query[len] = '\0';
    tc_model_set_search(&a->model, query);
    refilter(a);
}

void tc_app_do(tc_app *a, tc_action act, long arg) {
    static const char *const shuffles[] = { "off", "album", "plain", "smart" };
    static const char *const repeats[] = { "off", "one", "all" };
    char line[64];
    switch (act) {
    case TC_ACT_UP: case TC_ACT_DOWN: case TC_ACT_PAGE_UP:
    case TC_ACT_PAGE_DOWN: case TC_ACT_LEFT: case TC_ACT_RIGHT:
    case TC_ACT_SELECT: navigate(a, act); break;
    case TC_ACT_BACK: back(a); break;
    case TC_ACT_QUEUE:
        if (a->model.active_tab == TC_TAB_MOOD) tc_app_do(a, TC_ACT_LIFT, 0);
        else if (selected_track(a) != TC_UI_NO_FILTER)
            commandf(a, "QUEUE\tadd", selected_track(a));
        break;
    case TC_ACT_RATE:
        if (a->model.active_tab == TC_TAB_MOOD) tc_app_do(a, TC_ACT_PRIVATE, 0);
        else if (selected_track(a) != TC_UI_NO_FILTER)
            rate(a, selected_track(a),
                 tc_app_rating(a, selected_track(a)) % 5 + 1);
        break;
    case TC_ACT_MENU:
        if (a->menu_open) a->menu_open = 0;
        else open_menu(a);
        break;
    case TC_ACT_MENU_ITEM: menu_item(a, arg); break;
    case TC_ACT_WHY:
        a->why_open = !a->why_open;
        if (a->why_open && !(tc_app_connect(a, 0) &&
                             ask(a, "WHY", a->why, sizeof(a->why))))
            a->why[0] = '\0';
        break;
    case TC_ACT_SEARCH:
        set_tab(a, TC_TAB_LIBRARY);
        a->search_focus = 1;
        a->model.active_pane = TC_PANE_TRACK;
        break;
    case TC_ACT_ERASE: erase(a); break;
    case TC_ACT_TAB_NEXT: tc_model_tab_next(&a->model); set_tab(a, a->model.active_tab); break;
    case TC_ACT_TAB_PREV: tc_model_tab_prev(&a->model); set_tab(a, a->model.active_tab); break;
    case TC_ACT_TAB: set_tab(a, (tc_tab)arg); break;
    case TC_ACT_MOOD_TAB: set_tab(a, TC_TAB_MOOD); break;
    case TC_ACT_ROW: {
        int pane = (int)(arg % 8);
        uint32_t row = (uint32_t)(arg / 8);
        a->menu_open = a->search_focus = 0;
        if (row >= list_count(a, pane)) break;
        if (pane < 3) {
            a->model.active_pane = (tc_lib_pane)pane;
            choose(a, pane, row);
            if (a->model.layout != TC_LAYOUT_DESKTOP) tc_model_pane_next(&a->model);
        } else {
            if (pane == TC_PANE_TRACK) a->model.active_pane = TC_PANE_TRACK;
            list_of(a, pane)->sel = row;
        }
        break;
    }
    case TC_ACT_TOGGLE:
        /* TOGGLE from stopped starts the current track. */
        command(a, "TOGGLE");
        break;
    case TC_ACT_NEXT: command(a, "NEXT"); break;
    case TC_ACT_PREV: command(a, "PREV"); break;
    case TC_ACT_STOP: command(a, "STOP"); break;
    case TC_ACT_SHUFFLE: cycle(a, "SHUFFLE", a->st.shuffle, shuffles, 4); break;
    case TC_ACT_REPEAT: cycle(a, "REPEAT", a->st.repeat, repeats, 3); break;
    case TC_ACT_LIFT: command(a, a->st.lift ? "LIFT\tmatch" : "LIFT\tlift"); break;
    case TC_ACT_PRIVATE:
        command(a, a->st.private_mode ? "PRIVATE\toff" : "PRIVATE\ton");
        break;
    case TC_ACT_VOL_UP: case TC_ACT_VOL_DOWN: {
        int vol = a->st.volume + (act == TC_ACT_VOL_UP ? 5 : -5);
        commandf(a, "VOLUME", (unsigned long long)(vol < 0 ? 0 : vol > 100 ? 100 : vol));
        break;
    }
    case TC_ACT_VOLUME:
        commandf(a, "VOLUME", (unsigned long long)(arg < 0 ? 0 : arg > 100 ? 100 : arg));
        break;
    case TC_ACT_SEEK_BACK: case TC_ACT_SEEK_FWD: {
        uint64_t ms = a->st.pos_ms;
        if (act == TC_ACT_SEEK_FWD) ms += 10000u;
        else ms = ms > 10000u ? ms - 10000u : 0u;
        commandf(a, "SEEK", ms);
        break;
    }
    case TC_ACT_SEEK: {
        tc_track_rec tr;
        if (tc_library_get_track(&a->lib, a->st.idx, &tr) == TC_OK)
            commandf(a, "SEEK", (uint64_t)tr.duration_ms * (uint64_t)arg / 1000u);
        break;
    }
    case TC_ACT_BLOCK:
        if (arg >= 0 && arg < TC_APP_BLOCKS) a->block = (int)arg;
        read_top(a);
        break;
    case TC_ACT_PAD:
        set_mood(a, 1.0 - (double)(arg % 2048) / 500.0,
                 (double)(arg / 2048) / 500.0 - 1.0);
        break;
    case TC_ACT_POINT:
        if (arg >= 0 && (size_t)arg < a->moods.mood_point_count)
            set_mood(a, a->moods.mood_points[arg].energy,
                     a->moods.mood_points[arg].brightness);
        break;
    case TC_ACT_MOOD_CLEAR: command(a, "MOOD\tclear"); break;
    case TC_ACT_FOCUS: {
        double f = a->st.focus + (arg > 0 ? 0.5 : -0.5);
        snprintf(line, sizeof(line), "FOCUS\t%.2f", f < 0.5 ? 0.5 : f > 5.0 ? 5.0 : f);
        command(a, line);
        break;
    }
    case TC_ACT_PANE:
        if (arg >= TC_PANE_GENRE && arg <= TC_PANE_TRACK)
            a->model.active_pane = (tc_lib_pane)arg;
        break;
    case TC_ACT_QUEUE_REMOVE:
        if (a->queue_list.sel < a->queue_count) {
            commandf(a, "QUEUE\tremove", (unsigned long long)a->queue_list.sel);
            read_queue(a);
        }
        break;
    case TC_ACT_QUEUE_CLEAR: command(a, "QUEUE\tclear"); read_queue(a); break;
    case TC_ACT_QUIT_ALL:
        if (tc_app_connect(a, 0)) {
            char reply[64];
            (void)ask(a, "QUIT", reply, sizeof(reply));
        }
        a->quit = 1;
        break;
    case TC_ACT_NONE: break;
    }
    if (act != TC_ACT_QUIT_ALL && !a->quit) (void)tc_app_poll(a);
}
