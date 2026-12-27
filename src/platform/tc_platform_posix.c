/* SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 */
#define _POSIX_C_SOURCE 200809L

#include "tc_platform.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

static tc_status errno_to_status(int err) {
    switch (err) {
    case 0:
        return TC_OK;
    case EINVAL:
        return TC_ERR_INVALID;
    case ENOENT:
        return TC_ERR_NOT_FOUND;
    case ENOMEM:
        return TC_ERR_NO_MEMORY;
    case EACCES:
    case EPERM:
        return TC_ERR_PERMISSION;
    case EEXIST:
        return TC_ERR_EXISTS;
    case EAGAIN:
#if EWOULDBLOCK != EAGAIN
    case EWOULDBLOCK:
#endif
        return TC_ERR_WOULD_BLOCK;
    case ENOTSUP:
        return TC_ERR_UNSUPPORTED;
    default:
        return TC_ERR_IO;
    }
}

const char *tc_status_str(tc_status status) {
    switch (status) {
    case TC_OK:
        return "ok";
    case TC_ERR_INVALID:
        return "invalid argument";
    case TC_ERR_IO:
        return "i/o error";
    case TC_ERR_NOT_FOUND:
        return "not found";
    case TC_ERR_NO_MEMORY:
        return "out of memory";
    case TC_ERR_PERMISSION:
        return "permission denied";
    case TC_ERR_EXISTS:
        return "already exists";
    case TC_ERR_WOULD_BLOCK:
        return "would block";
    case TC_ERR_UNSUPPORTED:
        return "unsupported";
    case TC_ERR_OVERFLOW:
        return "buffer overflow";
    }
    return "unknown error";
}

tc_status tc_wall_time_sec(int64_t *out_sec) {
    struct timespec ts;
    if (out_sec == NULL) {
        return TC_ERR_INVALID;
    }
    if (clock_gettime(CLOCK_REALTIME, &ts) != 0) {
        return errno_to_status(errno);
    }
    *out_sec = (int64_t)ts.tv_sec;
    return TC_OK;
}

tc_status tc_monotonic_ns(uint64_t *out_ns) {
    struct timespec ts;
    if (out_ns == NULL) {
        return TC_ERR_INVALID;
    }
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) {
        return errno_to_status(errno);
    }
    if (ts.tv_sec < 0 || ts.tv_nsec < 0) {
        return TC_ERR_IO;
    }
    *out_ns = (uint64_t)ts.tv_sec * 1000000000ULL + (uint64_t)ts.tv_nsec;
    return TC_OK;
}

tc_status tc_file_replace_atomic(const char *src_path, const char *dst_path) {
    if (src_path == NULL || dst_path == NULL ||
        src_path[0] == '\0' || dst_path[0] == '\0') {
        return TC_ERR_INVALID;
    }
    if (rename(src_path, dst_path) != 0) {
        return errno_to_status(errno);
    }
    return TC_OK;
}

tc_status tc_dir_ensure(const char *dir_path) {
    char buf[4096];
    size_t len;
    size_t i;

    if (dir_path == NULL || dir_path[0] == '\0') {
        return TC_ERR_INVALID;
    }
    len = strlen(dir_path);
    if (len >= sizeof(buf)) {
        return TC_ERR_OVERFLOW;
    }
    memcpy(buf, dir_path, len + 1);

    while (len > 1 && buf[len - 1] == '/') {
        buf[len - 1] = '\0';
        len--;
    }

    for (i = 1; i < len; i++) {
        if (buf[i] == '/') {
            buf[i] = '\0';
            if (mkdir(buf, 0700) != 0 && errno != EEXIST) {
                return errno_to_status(errno);
            }
            buf[i] = '/';
        }
    }
    if (mkdir(buf, 0700) != 0 && errno != EEXIST) {
        return errno_to_status(errno);
    }
    return TC_OK;
}

int tc_path_exists(const char *path) {
    struct stat st;
    if (path == NULL || path[0] == '\0') {
        return (int)TC_ERR_INVALID;
    }
    if (stat(path, &st) == 0) {
        return 1;
    }
    if (errno == ENOENT) {
        return 0;
    }
    return (int)errno_to_status(errno);
}

static tc_status write_joined(char *out, size_t out_cap,
                              const char *base, const char *suffix) {
    int n;
    if (out == NULL || out_cap == 0 || base == NULL || base[0] == '\0') {
        return TC_ERR_INVALID;
    }
    n = snprintf(out, out_cap, "%s%s", base, suffix);
    if (n < 0) {
        return TC_ERR_IO;
    }
    if ((size_t)n >= out_cap) {
        return TC_ERR_OVERFLOW;
    }
    return TC_OK;
}

static tc_status resolve_xdg_dir(char *out, size_t out_cap,
                                 const char *env_var,
                                 const char *home_fallback) {
    const char *env = getenv(env_var);
    const char *home;

    if (env != NULL && env[0] == '/') {
        return write_joined(out, out_cap, env, "/thoughtcrime");
    }
    home = getenv("HOME");
    if (home == NULL || home[0] == '\0') {
        return TC_ERR_NOT_FOUND;
    }
    return write_joined(out, out_cap, home, home_fallback);
}

tc_status tc_config_dir(char *out, size_t out_cap) {
    return resolve_xdg_dir(out, out_cap, "XDG_CONFIG_HOME",
                           "/.config/thoughtcrime");
}

tc_status tc_state_dir(char *out, size_t out_cap) {
    return resolve_xdg_dir(out, out_cap, "XDG_STATE_HOME",
                           "/.local/state/thoughtcrime");
}

tc_status tc_runtime_dir(char *out, size_t out_cap) {
    const char *env = getenv("XDG_RUNTIME_DIR");
    if (env != NULL && env[0] == '/') {
        return write_joined(out, out_cap, env, "/thoughtcrime");
    }
    return tc_state_dir(out, out_cap);
}

tc_status tc_mmap_open_ro(const char *path, tc_mmap *out) {
    int fd;
    struct stat st;
    void *ptr;

    if (path == NULL || path[0] == '\0' || out == NULL) {
        return TC_ERR_INVALID;
    }
    out->data = NULL;
    out->size = 0;
    out->handle = NULL;

    fd = open(path, O_RDONLY);
    if (fd < 0) {
        return errno_to_status(errno);
    }
    if (fstat(fd, &st) != 0) {
        tc_status err = errno_to_status(errno);
        close(fd);
        return err;
    }
    if (st.st_size < 0) {
        close(fd);
        return TC_ERR_IO;
    }
    if (st.st_size == 0) {
        close(fd);
        return TC_OK;
    }
    ptr = mmap(NULL, (size_t)st.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
    close(fd);
    if (ptr == MAP_FAILED) {
        return errno_to_status(errno);
    }
    out->data = (const uint8_t *)ptr;
    out->size = (size_t)st.st_size;
    out->handle = ptr;
    return TC_OK;
}

void tc_mmap_close(tc_mmap *map) {
    if (map == NULL) {
        return;
    }
    if (map->handle != NULL && map->size > 0) {
        (void)munmap(map->handle, map->size);
    }
    map->data = NULL;
    map->size = 0;
    map->handle = NULL;
}
