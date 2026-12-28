/* SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 */
#include "common/tc_config.h"
#include "common/tc_version.h"
#include "daemon/tc_protocol.h"
#include "daemon/tc_playback.h"
#include "daemon/tc_state.h"
#include "platform/tc_platform.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_CLIENTS 32

typedef struct tc_client {
    int fd;
    int subscribed;
    char buf[TC_PROTO_LINE_MAX];
    size_t len;
    int overflow;
} tc_client;

typedef struct tc_daemon {
    tc_config cfg;
    tc_player_state state;
    tc_playback playback;
    char config_dir[1024];
    char state_dir[1024];
    char state_path[1280];
    char socket_path[1280];
    char lock_path[1280];
    int listen_fd;
    int lock_fd;
    tc_client clients[MAX_CLIENTS];
} tc_daemon;

static void on_cfg_warn(const char *file, uint32_t line_no,
                        const char *reason, void *userdata) {
    (void)userdata;
    fprintf(stderr, "moth: %s:%u: %s\n", file, (unsigned int)line_no, reason);
}

static uint32_t reload_configs(void *userdata) {
    tc_daemon *d = (tc_daemon *)userdata;
    char moth_conf[1280];
    char moods_conf[1280];
    uint32_t w1 = 0, w2 = 0;

    tc_config_defaults(&d->cfg);
    snprintf(moth_conf, sizeof(moth_conf), "%s/moth.conf", d->config_dir);
    if (tc_path_exists(moth_conf) == 0) {
        char legacy[1280];
        snprintf(legacy, sizeof(legacy), "%s/moart.conf", d->config_dir);
        if (tc_path_exists(legacy) == 1) {
            snprintf(moth_conf, sizeof(moth_conf), "%s", legacy);
            fprintf(stderr, "moth: using legacy config %s; rename to moth.conf when ready\n", legacy);
        }
    }
    snprintf(moods_conf, sizeof(moods_conf), "%s/moods.conf", d->config_dir);
    (void)tc_config_load_moth(&d->cfg, moth_conf, on_cfg_warn, NULL, &w1);
    (void)tc_config_load_moods(&d->cfg, moods_conf, on_cfg_warn, NULL, &w2);
    return w1 + w2;
}

static void broadcast_event(tc_daemon *d, const char *ev) {
    int i;
    size_t len;
    if (ev == NULL || ev[0] == '\0') return;
    len = strlen(ev);
    for (i = 0; i < MAX_CLIENTS; i++) {
        if (d->clients[i].fd >= 0 && d->clients[i].subscribed) {
            (void)tc_ipc_write_all(d->clients[i].fd, ev, len);
        }
    }
}

static void drop_client(tc_client *c) {
    if (c->fd >= 0) tc_ipc_close(c->fd);
    memset(c, 0, sizeof(*c));
    c->fd = -1;
}

static int run_server(tc_daemon *d) {
    int running = 1;
    int i;

    for (i = 0; i < MAX_CLIENTS; i++) d->clients[i].fd = -1;

    while (running) {
        int fds[MAX_CLIENTS + 1];
        int ready[MAX_CLIENTS + 1];
        int map_idx[MAX_CLIENTS + 1];
        int nfds = 0;
        int rc;

        fds[nfds] = d->listen_fd;
        map_idx[nfds] = -1;
        nfds++;
        for (i = 0; i < MAX_CLIENTS; i++) {
            if (d->clients[i].fd >= 0) {
                fds[nfds] = d->clients[i].fd;
                map_idx[nfds] = i;
                nfds++;
            }
        }

        /* Wake for the decoder only while audio is playing. */
        rc = tc_ipc_wait_readable(fds, ready, nfds,
            d->state.play_state == TC_PLAY_PLAYING ? 20 : -1);
        if (rc < 0) break;
        if (tc_playback_tick(&d->playback)) {
            char ev[128];
            d->state = d->playback.state;
            snprintf(ev, sizeof(ev), "EV\tSTATE\t%s\n", tc_play_state_str(d->state.play_state));
            broadcast_event(d, ev);
            (void)tc_state_save_atomic(&d->state, d->state_path);
        } else {
            d->state = d->playback.state;
        }

        for (i = 0; i < nfds; i++) {
            if (!ready[i]) continue;
            if (map_idx[i] == -1) {
                int cfd = tc_ipc_accept(d->listen_fd);
                if (cfd >= 0) {
                    int slot;
                    for (slot = 0; slot < MAX_CLIENTS; slot++) {
                        if (d->clients[slot].fd < 0) {
                            d->clients[slot].fd = cfd;
                            d->clients[slot].subscribed = 0;
                            d->clients[slot].len = 0;
                            d->clients[slot].overflow = 0;
                            break;
                        }
                    }
                    if (slot == MAX_CLIENTS) tc_ipc_close(cfd);
                }
            } else {
                tc_client *c = &d->clients[map_idx[i]];
                char tmp[1024];
                int n = tc_ipc_read(c->fd, tmp, sizeof(tmp));
                int j;
                if (n <= 0) {
                    drop_client(c);
                    continue;
                }
                for (j = 0; j < n; j++) {
                    char ch = tmp[j];
                    if (ch == '\n') {
                        tc_proto_result res;
                        tc_player_state before;
                        if (c->overflow) {
                            static const char *err =
                                "ERR\tTOO_LONG\tline exceeds 4096 bytes\n";
                            (void)tc_ipc_write_all(c->fd, err, strlen(err));
                            c->overflow = 0;
                            c->len = 0;
                            continue;
                        }
                        c->buf[c->len] = '\0';
                        before = d->state;
                        tc_proto_handle(&d->state, c->buf, reload_configs, d, &res);
                        d->playback.state = d->state;
                        if (res.reload) {
                            d->playback.state.play_state = TC_PLAY_STOPPED;
                            d->playback.state.pos_ms = 0;
                            tc_playback_apply(&d->playback, &before, "STOP", &res);
                            d->playback.config = d->cfg;
                            tc_engine_set_rg(&d->playback.engine, (tc_rg_mode)d->cfg.rg_mode,
                                             d->cfg.preamp_db, d->cfg.clip_prevent);
                            (void)tc_playback_load_library(&d->playback);
                        } else tc_playback_apply(&d->playback, &before, c->buf, &res);
                        d->state = d->playback.state;
                        c->len = 0;
                        if (res.subscribe) c->subscribed = 1;
                        (void)tc_ipc_write_all(c->fd, res.reply, strlen(res.reply));
                        if (res.state_dirty) {
                            (void)tc_state_save_atomic(&d->state, d->state_path);
                        }
                        if (res.event[0] != '\0') {
                            broadcast_event(d, res.event);
                        }
                        if (res.quit) {
                            running = 0;
                            break;
                        }
                    } else if (c->len + 1u < sizeof(c->buf)) {
                        c->buf[c->len++] = ch;
                    } else {
                        c->overflow = 1;
                    }
                }
            }
        }
    }

    for (i = 0; i < MAX_CLIENTS; i++) drop_client(&d->clients[i]);
    return 0;
}

int main(int argc, char **argv) {
    tc_daemon d;
    const char *sock_arg = NULL;
    const char *state_arg = NULL;
    const char *cfg_arg = NULL;
    char def_dir[1024];
    int i;
    int headless = 0;
    tc_status st;

    memset(&d, 0, sizeof(d));
    d.listen_fd = -1;
    d.lock_fd = -1;

    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--version") == 0) {
            puts(TC_MOTH_NAME " " TC_VERSION);
            return 0;
        }
        if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            puts("Usage: " TC_MOTH_NAME " [--socket <path>] [--state <dir>] [--config <dir>] [--headless]");
            puts(TC_APP_NAME " Ministry of Truth, Heightened (daemon).");
            return 0;
        }
        if (strcmp(argv[i], "--socket") == 0 && i + 1 < argc) {
            sock_arg = argv[++i];
        } else if (strcmp(argv[i], "--state") == 0 && i + 1 < argc) {
            state_arg = argv[++i];
        } else if (strcmp(argv[i], "--config") == 0 && i + 1 < argc) {
            cfg_arg = argv[++i];
        } else if (strcmp(argv[i], "--headless") == 0) {
            headless = 1;
        } else {
            fprintf(stderr, "%s: unknown option: %s\n", TC_MOTH_NAME, argv[i]);
            return 1;
        }
    }

    if (cfg_arg != NULL) {
        snprintf(d.config_dir, sizeof(d.config_dir), "%s", cfg_arg);
    } else if (tc_config_dir(def_dir, sizeof(def_dir)) == TC_OK) {
        snprintf(d.config_dir, sizeof(d.config_dir), "%s", def_dir);
    }
    if (state_arg != NULL) {
        snprintf(d.state_dir, sizeof(d.state_dir), "%s", state_arg);
    } else if (tc_state_dir(def_dir, sizeof(def_dir)) == TC_OK) {
        snprintf(d.state_dir, sizeof(d.state_dir), "%s", def_dir);
    }
    (void)tc_dir_ensure(d.state_dir);

    if (sock_arg != NULL) {
        snprintf(d.socket_path, sizeof(d.socket_path), "%s", sock_arg);
    } else if (tc_runtime_dir(def_dir, sizeof(def_dir)) == TC_OK) {
        (void)tc_dir_ensure(def_dir);
        snprintf(d.socket_path, sizeof(d.socket_path), "%s/moth.sock", def_dir);
    } else {
        snprintf(d.socket_path, sizeof(d.socket_path), "%s/moth.sock", d.state_dir);
    }
    snprintf(d.state_path, sizeof(d.state_path), "%s/state", d.state_dir);
    snprintf(d.lock_path, sizeof(d.lock_path), "%s/moth.lock", d.state_dir);

    st = tc_lock_acquire(d.lock_path, &d.lock_fd);
    if (st == TC_ERR_EXISTS) {
        fprintf(stderr, "%s: already running\n", TC_MOTH_NAME);
        return 1;
    }
    if (st != TC_OK) {
        fprintf(stderr, "%s: lock failed: %s\n", TC_MOTH_NAME, tc_status_str(st));
        return 1;
    }

    (void)reload_configs(&d);
    tc_state_defaults(&d.state);
    d.state.shuffle = (tc_shuffle_mode)d.cfg.default_shuffle;
    d.state.focus = d.cfg.focus;
    (void)tc_state_load(&d.state, d.state_path);
    d.state.play_state = TC_PLAY_STOPPED;
    st = tc_playback_init(&d.playback, &d.cfg, d.state_dir, d.state_path, headless);
    if (st != TC_OK) {
        fprintf(stderr, "%s: playback initialization failed: %s\n", TC_MOTH_NAME, tc_status_str(st));
        tc_lock_release(d.lock_fd, d.lock_path);
        return 1;
    }
    d.playback.state = d.state;
    tc_playback_refresh_preferences(&d.playback);

    st = tc_ipc_listen(d.socket_path, &d.listen_fd);
    if (st != TC_OK) {
        fprintf(stderr, "%s: listen failed: %s\n", TC_MOTH_NAME, tc_status_str(st));
        tc_lock_release(d.lock_fd, d.lock_path);
        tc_playback_close(&d.playback);
        return 1;
    }

    (void)run_server(&d);
    tc_playback_close(&d.playback);

    tc_ipc_close(d.listen_fd);
    tc_ipc_unlink(d.socket_path);
    tc_lock_release(d.lock_fd, d.lock_path);
    return 0;
}
