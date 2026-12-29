/* SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 */
#define _POSIX_C_SOURCE 200809L
#define _FILE_OFFSET_BITS 64

#include "tc_platform.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/wait.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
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

tc_status tc_next_day_sec(int64_t now, int64_t *out_sec) {
    time_t t = (time_t)now, next;
    struct tm local;
    if (!out_sec || (int64_t)t != now || !localtime_r(&t, &local)) return TC_ERR_INVALID;
    if (local.tm_hour >= 4) local.tm_mday++;
    local.tm_hour = 4;
    local.tm_min = local.tm_sec = 0;
    local.tm_isdst = -1;
    next = mktime(&local);
    if (next == (time_t)-1 || (int64_t)next <= now) return TC_ERR_IO;
    *out_sec = (int64_t)next;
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

tc_status tc_file_stat(const char *path, uint64_t *out_size,
                       int64_t *out_mtime_sec) {
    struct stat st;
    if (path == NULL || path[0] == '\0') {
        return TC_ERR_INVALID;
    }
    if (stat(path, &st) != 0) {
        return errno_to_status(errno);
    }
    if (!S_ISREG(st.st_mode) || st.st_size < 0) {
        return TC_ERR_INVALID;
    }
    if (out_size != NULL) {
        *out_size = (uint64_t)st.st_size;
    }
    if (out_mtime_sec != NULL) {
        *out_mtime_sec = (int64_t)st.st_mtime;
    }
    return TC_OK;
}

typedef struct tc_str_vec {
    char **items;
    size_t count;
    size_t cap;
} tc_str_vec;

static int cmp_str_ptr(const void *a, const void *b) {
    const char *sa = *(const char *const *)a;
    const char *sb = *(const char *const *)b;
    return strcmp(sa, sb);
}

static void str_vec_free(tc_str_vec *v) {
    size_t i;
    for (i = 0; i < v->count; i++) {
        free(v->items[i]);
    }
    free(v->items);
    v->items = NULL;
    v->count = 0;
    v->cap = 0;
}

static tc_status str_vec_push(tc_str_vec *v, const char *s) {
    size_t len = strlen(s);
    char *copy;
    if (v->count == v->cap) {
        size_t new_cap = (v->cap == 0) ? 16 : v->cap * 2;
        char **next = (char **)realloc(v->items, new_cap * sizeof(char *));
        if (next == NULL) {
            return TC_ERR_NO_MEMORY;
        }
        v->items = next;
        v->cap = new_cap;
    }
    copy = (char *)malloc(len + 1);
    if (copy == NULL) {
        return TC_ERR_NO_MEMORY;
    }
    memcpy(copy, s, len + 1);
    v->items[v->count++] = copy;
    return TC_OK;
}

static tc_status walk_rec(const char *dir, tc_walk_cb cb, void *userdata) {
    DIR *dp;
    struct dirent *ent;
    tc_str_vec names = {0, 0, 0};
    tc_status err = TC_OK;
    size_t i;

    dp = opendir(dir);
    if (dp == NULL) {
        return errno_to_status(errno);
    }
    while ((ent = readdir(dp)) != NULL) {
        if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) {
            continue;
        }
        err = str_vec_push(&names, ent->d_name);
        if (err != TC_OK) {
            closedir(dp);
            str_vec_free(&names);
            return err;
        }
    }
    closedir(dp);

    if (names.count > 1) {
        qsort(names.items, names.count, sizeof(char *), cmp_str_ptr);
    }

    for (i = 0; i < names.count; i++) {
        char full[4096];
        struct stat st;
        size_t dlen = strlen(dir);
        int n = snprintf(full, sizeof(full), "%s%s%s", dir,
                         (dlen > 0 && dir[dlen - 1] == '/') ? "" : "/",
                         names.items[i]);
        if (n < 0 || (size_t)n >= sizeof(full)) {
            continue;
        }
        if (lstat(full, &st) != 0) {
            continue;
        }
        if (S_ISDIR(st.st_mode)) {
            (void)walk_rec(full, cb, userdata);
        } else if (S_ISREG(st.st_mode) && st.st_size >= 0) {
            cb(full, (uint64_t)st.st_size, (int64_t)st.st_mtime, userdata);
        }
    }

    str_vec_free(&names);
    return TC_OK;
}

tc_status tc_dir_walk(const char *root_dir, tc_walk_cb cb, void *userdata) {
    if (root_dir == NULL || root_dir[0] == '\0' || cb == NULL) {
        return TC_ERR_INVALID;
    }
    return walk_rec(root_dir, cb, userdata);
}

tc_status tc_lock_acquire(const char *path, int *out_fd) {
    int fd;
    struct flock fl;
    if (path == NULL || out_fd == NULL) return TC_ERR_INVALID;
    fd = open(path, O_CREAT | O_RDWR, 0600);
    if (fd < 0) return errno_to_status(errno);
    memset(&fl, 0, sizeof(fl));
    fl.l_type = F_WRLCK;
    fl.l_whence = SEEK_SET;
    fl.l_start = 0;
    fl.l_len = 0;
    if (fcntl(fd, F_SETLK, &fl) != 0) {
        int e = errno;
        close(fd);
        if (e == EACCES || e == EAGAIN) return TC_ERR_EXISTS;
        return errno_to_status(e);
    }
    *out_fd = fd;
    return TC_OK;
}

void tc_lock_release(int fd, const char *path) {
    (void)path; /* Keep the inode stable across successive owners. */
    if (fd >= 0) close(fd);
}

tc_status tc_ipc_listen(const char *path, int *out_fd) {
    int fd;
    struct sockaddr_un addr;
    if (path == NULL || out_fd == NULL) return TC_ERR_INVALID;
    if (strlen(path) >= sizeof(addr.sun_path)) return TC_ERR_OVERFLOW;

    (void)unlink(path);
    fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) return errno_to_status(errno);

    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    memcpy(addr.sun_path, path, strlen(path) + 1);
    if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) != 0) {
        tc_status err = errno_to_status(errno);
        close(fd);
        return err;
    }
    (void)chmod(path, 0600); /* owner-only socket */
    if (listen(fd, 16) != 0) {
        tc_status err = errno_to_status(errno);
        close(fd);
        (void)unlink(path);
        return err;
    }
    *out_fd = fd;
    return TC_OK;
}

int tc_ipc_accept(int listen_fd) {
    return accept(listen_fd, NULL, NULL);
}

int tc_ipc_connect(const char *path) {
    int fd;
    struct sockaddr_un addr;
    if (path == NULL || strlen(path) >= sizeof(addr.sun_path)) return -1;
    fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    memcpy(addr.sun_path, path, strlen(path) + 1);
    if (connect(fd, (struct sockaddr *)&addr, sizeof(addr)) != 0) {
        close(fd);
        return -1;
    }
    return fd;
}

void tc_ipc_close(int fd) {
    if (fd >= 0) close(fd);
}

int tc_ipc_read(int fd, char *buf, size_t cap) {
    ssize_t n;
    if (fd < 0 || buf == NULL || cap == 0) return -1;
    n = read(fd, buf, cap);
    return (int)n;
}

int tc_ipc_write_all(int fd, const char *buf, size_t len) {
    size_t sent = 0;
    if (fd < 0 || buf == NULL) return -1;
    while (sent < len) {
#ifdef MSG_NOSIGNAL
        ssize_t n = send(fd, buf + sent, len - sent, MSG_NOSIGNAL);
#else
        ssize_t n = write(fd, buf + sent, len - sent);
#endif
        if (n <= 0) {
            if (n < 0 && errno == EINTR) continue;
            return -1;
        }
        sent += (size_t)n;
    }
    return 0;
}

int tc_ipc_wait_readable(const int *fds, int *ready, int count, int timeout_ms) {
    struct pollfd pfds[64];
    int i, rc;
    if (count <= 0 || count > 64) return -1;
    for (i = 0; i < count; i++) {
        pfds[i].fd = fds[i];
        pfds[i].events = POLLIN;
        pfds[i].revents = 0;
        ready[i] = 0;
    }
    rc = poll(pfds, (nfds_t)count, timeout_ms);
    if (rc < 0) return (errno == EINTR) ? 0 : -1;
    for (i = 0; i < count; i++) {
        if (pfds[i].revents & (POLLIN | POLLHUP | POLLERR)) {
            ready[i] = 1;
        }
    }
    return rc;
}

void tc_ipc_unlink(const char *path) {
    if (path != NULL) (void)unlink(path);
}

FILE *tc_file_open(const char *path, const char *mode) {
    if (path == NULL || mode == NULL) return NULL;
    return fopen(path, mode);
}

int tc_file_remove(const char *path) {
    if (path == NULL) return -1;
    return remove(path);
}

int tc_file_seek(FILE *file, int64_t offset, int origin) {
    if (file == NULL) return -1;
    return fseeko(file, (off_t)offset, origin);
}

int64_t tc_file_tell(FILE *file) {
    if (file == NULL) return -1;
    return (int64_t)ftello(file);
}

void tc_sleep_ms(unsigned int ms) {
    struct timespec ts;
    ts.tv_sec = (time_t)(ms / 1000u);
    ts.tv_nsec = (long)(ms % 1000u) * 1000000L;
    while (nanosleep(&ts, &ts) != 0 && errno == EINTR) {}
}

void tc_sibling_program(const char *name, char *out, size_t cap) {
    char self[1024];
    ssize_t n = readlink("/proc/self/exe", self, sizeof(self) - 1u);
    (void)snprintf(out, cap, "%s", name);
    if (n > 0) {
        char *slash, *suffix, path[1280];
        int len;
        self[n] = '\0';
        slash = strrchr(self, '/');
        if (slash == NULL) return;
        *slash = '\0';
        suffix = strchr(slash + 1, '.'); /* PortMaster: tpd.aarch64 */
        len = snprintf(path, sizeof(path), "%s/%s%s%s", self, name,
                       suffix ? "." : "", suffix ? suffix + 1 : "");
        if (len > 0 && (size_t)len < sizeof(path) && access(path, X_OK) == 0)
            (void)snprintf(out, cap, "%s", path);
    }
}

tc_status tc_spawn_detached(const char *const argv[], const char *log_path) {
    int report[2], err = 0;
    ssize_t n;
    pid_t pid;
    if (argv == NULL || argv[0] == NULL || pipe(report) != 0) return TC_ERR_IO;
    (void)fcntl(report[1], F_SETFD, FD_CLOEXEC);
    pid = fork();
    if (pid < 0) {
        close(report[0]);
        close(report[1]);
        return TC_ERR_IO;
    }
    if (pid == 0) {
        /* Double fork: the program is adopted by init and has no terminal. */
        int fd, null_fd, log_fd = -1;
        long max_fd;
        if (setsid() < 0) _exit(1);
        pid = fork();
        if (pid != 0) _exit(pid < 0 ? 1 : 0);
        null_fd = open("/dev/null", O_RDWR);
        if (log_path) log_fd = open(log_path, O_WRONLY | O_CREAT | O_TRUNC, 0600);
        if (null_fd >= 0) {
            (void)dup2(null_fd, 0);
            (void)dup2(null_fd, 1);
            (void)dup2(log_fd >= 0 ? log_fd : null_fd, 2);
        }
        max_fd = sysconf(_SC_OPEN_MAX);
        if (max_fd < 0 || max_fd > 1024) max_fd = 1024;
        for (fd = 3; fd < (int)max_fd; fd++)
            if (fd != report[1]) close(fd);
        execvp(argv[0], (char *const *)argv);
        err = errno;
        n = write(report[1], &err, sizeof(err));
        _exit(n < 0 ? 126 : 127);
    }
    close(report[1]);
    while (waitpid(pid, NULL, 0) < 0 && errno == EINTR) {}
    do { n = read(report[0], &err, sizeof(err)); } while (n < 0 && errno == EINTR);
    close(report[0]);
    return n == 0 ? TC_OK : errno_to_status(err);
}

static int quit_pipe[2] = { -1, -1 };

static void on_quit_signal(int sig) {
    int saved = errno;
    ssize_t n = write(quit_pipe[1], "q", 1);
    (void)sig;
    (void)n;
    errno = saved;
}

int tc_quit_signal_fd(void) {
    struct sigaction sa;
    if (quit_pipe[0] >= 0) return quit_pipe[0];
    if (pipe(quit_pipe) != 0) return -1;
    (void)fcntl(quit_pipe[0], F_SETFD, FD_CLOEXEC);
    (void)fcntl(quit_pipe[1], F_SETFD, FD_CLOEXEC);
    (void)fcntl(quit_pipe[1], F_SETFL, O_NONBLOCK);
    memset(&sa, 0, sizeof(sa));
    sigemptyset(&sa.sa_mask);
    sa.sa_handler = on_quit_signal;
    (void)sigaction(SIGINT, &sa, NULL);
    (void)sigaction(SIGTERM, &sa, NULL);
    (void)sigaction(SIGHUP, &sa, NULL);
    sa.sa_handler = SIG_IGN;
    (void)sigaction(SIGPIPE, &sa, NULL);
    return quit_pipe[0];
}
