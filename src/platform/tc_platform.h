/* SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 */
#ifndef TC_PLATFORM_H
#define TC_PLATFORM_H

/*
 * Platform abstraction contract.
 *
 * All OS-specific APIs (POSIX.1-2008, Win32, Android, ESP-IDF) live solely in
 * src/platform/. Core modules must include only this header and ISO C11
 * headers.
 *
 * Cardputer compatibility: memory mapping and separate processes are optional.
 * Callers must check TC_ERR_UNSUPPORTED and fall back where required.
 */

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

typedef enum tc_status {
    TC_OK = 0,
    TC_ERR_INVALID = -1,
    TC_ERR_IO = -2,
    TC_ERR_NOT_FOUND = -3,
    TC_ERR_NO_MEMORY = -4,
    TC_ERR_PERMISSION = -5,
    TC_ERR_EXISTS = -6,
    TC_ERR_WOULD_BLOCK = -7,
    TC_ERR_UNSUPPORTED = -8,
    TC_ERR_OVERFLOW = -9
} tc_status;

/* Returns a static NUL-terminated description for status. */
const char *tc_status_str(tc_status status);

/* Wall-clock time in Unix seconds and monotonic clock in nanoseconds. */
tc_status tc_wall_time_sec(int64_t *out_sec);
/* Next local 04:00, used for temporary listening blocks. */
tc_status tc_next_day_sec(int64_t now, int64_t *out_sec);
tc_status tc_monotonic_ns(uint64_t *out_ns);

/*
 * Atomically replace dst_path with src_path (same directory/filesystem).
 * Fails without modifying dst_path on error.
 */
tc_status tc_file_replace_atomic(const char *src_path, const char *dst_path);

/* Ensures directory dir_path exists (creating parent components as needed). */
tc_status tc_dir_ensure(const char *dir_path);

/* Open and remove UTF-8 paths on every platform. */
FILE *tc_file_open(const char *path, const char *mode);
int tc_file_remove(const char *path);
int tc_file_seek(FILE *file, int64_t offset, int origin);
int64_t tc_file_tell(FILE *file);

/* Returns 1 if path exists, 0 if not found, or negative tc_status on error. */
int tc_path_exists(const char *path);

/*
 * Resolves the user's configuration/state/runtime directory paths into caller
 * buffers. Returns TC_ERR_OVERFLOW if out_cap is too small.
 */
tc_status tc_config_dir(char *out, size_t out_cap);
tc_status tc_state_dir(char *out, size_t out_cap);
tc_status tc_runtime_dir(char *out, size_t out_cap);

/*
 * Optional read-only file mapping.
 * Implementations without mmap (e.g. Cardputer) return TC_ERR_UNSUPPORTED.
 */
typedef struct tc_mmap {
    const uint8_t *data;
    size_t size;
    void *handle;
} tc_mmap;

tc_status tc_mmap_open_ro(const char *path, tc_mmap *out);
void tc_mmap_close(tc_mmap *map);

/* Queries regular file size and modification time (Unix seconds). */
tc_status tc_file_stat(const char *path, uint64_t *out_size,
                       int64_t *out_mtime_sec);

/*
 * Recursively visits every regular file under root_dir in lexicographical
 * (byte-wise sorted) path order so results never depend on filesystem order.
 */
typedef void (*tc_walk_cb)(const char *path, uint64_t size, int64_t mtime_sec,
                           void *userdata);
tc_status tc_dir_walk(const char *root_dir, tc_walk_cb cb, void *userdata);

/*
 * Single-instance lock (owner-only). Returns TC_ERR_EXISTS if another instance
 * holds the lock.
 */
tc_status tc_lock_acquire(const char *path, int *out_fd);
void tc_lock_release(int fd, const char *path);

/* Owner-only local IPC socket (Unix socket on POSIX, named pipe on Windows). */
tc_status tc_ipc_listen(const char *path, int *out_fd);
int tc_ipc_accept(int listen_fd);
int tc_ipc_connect(const char *path);
void tc_ipc_close(int fd);
int tc_ipc_read(int fd, char *buf, size_t cap);
int tc_ipc_write_all(int fd, const char *buf, size_t len);
/* Waits until any fd in fds[0..count-1] is readable. Writes ready flags (0/1). */
int tc_ipc_wait_readable(const int *fds, int *ready, int count, int timeout_ms);
void tc_ipc_unlink(const char *path);

/* Process and desktop integration (not used on Cardputer). */
void tc_sleep_ms(unsigned int ms);
/* Full path of a program installed beside this one (same suffix), else name. */
void tc_sibling_program(const char *name, char *out, size_t cap);
/* Starts argv[0] detached from this process; stderr goes to log_path if set. */
tc_status tc_spawn_detached(const char *const argv[], const char *log_path);
/* Descriptor that becomes readable on SIGINT/SIGTERM/SIGHUP, or -1. */
int tc_quit_signal_fd(void);

/*
 * Tray icon. Menu actions arrive as protocol command lines, or "@open".
 * Linux: StatusNotifierItem through the system libdbus, loaded at run time;
 * tc_tray_fd is polled by the caller, which then drains tc_tray_dispatch.
 * Windows: runs its own thread and talks to ipc_path itself (fd is -1).
 */
typedef struct tc_tray tc_tray;
tc_tray *tc_tray_open(const char *ipc_path); /* NULL if there is no tray */
int tc_tray_fd(const tc_tray *tray);
const char *tc_tray_dispatch(tc_tray *tray); /* NULL when drained */
void tc_tray_close(tc_tray *tray);

#endif /* TC_PLATFORM_H */
