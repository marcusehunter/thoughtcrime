/* SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 */
/* Win32 implementation. Paths at the project boundary are UTF-8. */
#define WIN32_LEAN_AND_MEAN
#define _WIN32_WINNT 0x0601
#include "platform/tc_platform.h"

#include <windows.h>
#include <sddl.h>
#include <shellapi.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <wchar.h>

#define TC_WIN_PATH 4096
#define TC_WIN_HANDLES 80

static tc_status win_status(DWORD e) {
    switch (e) {
    case ERROR_SUCCESS: return TC_OK;
    case ERROR_FILE_NOT_FOUND:
    case ERROR_PATH_NOT_FOUND: return TC_ERR_NOT_FOUND;
    case ERROR_ACCESS_DENIED: return TC_ERR_PERMISSION;
    case ERROR_ALREADY_EXISTS:
    case ERROR_FILE_EXISTS: return TC_ERR_EXISTS;
    case ERROR_NOT_ENOUGH_MEMORY:
    case ERROR_OUTOFMEMORY: return TC_ERR_NO_MEMORY;
    case ERROR_INVALID_PARAMETER: return TC_ERR_INVALID;
    default: return TC_ERR_IO;
    }
}

const char *tc_status_str(tc_status s) {
    switch (s) {
    case TC_OK: return "ok";
    case TC_ERR_INVALID: return "invalid argument";
    case TC_ERR_IO: return "i/o error";
    case TC_ERR_NOT_FOUND: return "not found";
    case TC_ERR_NO_MEMORY: return "out of memory";
    case TC_ERR_PERMISSION: return "permission denied";
    case TC_ERR_EXISTS: return "already exists";
    case TC_ERR_WOULD_BLOCK: return "would block";
    case TC_ERR_UNSUPPORTED: return "unsupported";
    case TC_ERR_OVERFLOW: return "buffer overflow";
    }
    return "unknown error";
}

static int wide_path(const char *s, wchar_t *out, int cap) {
    return s != NULL && MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
                                             s, -1, out, cap) > 0;
}

static int utf8_path(const wchar_t *s, char *out, int cap) {
    return WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, s, -1,
                               out, cap, NULL, NULL) > 0;
}

static int64_t file_seconds(FILETIME ft) {
    ULARGE_INTEGER n;
    n.LowPart = ft.dwLowDateTime;
    n.HighPart = ft.dwHighDateTime;
    return (int64_t)(n.QuadPart / 10000000ULL) - 11644473600LL;
}

tc_status tc_wall_time_sec(int64_t *out) {
    FILETIME ft;
    if (out == NULL) return TC_ERR_INVALID;
    GetSystemTimeAsFileTime(&ft);
    *out = file_seconds(ft);
    return TC_OK;
}

tc_status tc_next_day_sec(int64_t now, int64_t *out_sec) {
    __time64_t t = (__time64_t)now, next;
    struct tm local;
    if (!out_sec || _localtime64_s(&local, &t) != 0) return TC_ERR_INVALID;
    if (local.tm_hour >= 4) local.tm_mday++;
    local.tm_hour = 4;
    local.tm_min = local.tm_sec = 0;
    local.tm_isdst = -1;
    next = _mktime64(&local);
    if (next == (__time64_t)-1 || next <= t) return TC_ERR_IO;
    *out_sec = (int64_t)next;
    return TC_OK;
}

tc_status tc_monotonic_ns(uint64_t *out) {
    LARGE_INTEGER counter, frequency;
    uint64_t q, f;
    if (out == NULL) return TC_ERR_INVALID;
    if (!QueryPerformanceCounter(&counter) ||
        !QueryPerformanceFrequency(&frequency) || frequency.QuadPart <= 0)
        return TC_ERR_IO;
    q = (uint64_t)counter.QuadPart;
    f = (uint64_t)frequency.QuadPart;
    *out = (q / f) * 1000000000ULL + (q % f) * 1000000000ULL / f;
    return TC_OK;
}

FILE *tc_file_open(const char *path, const char *mode) {
    wchar_t p[TC_WIN_PATH], m[16];
    if (!wide_path(path, p, TC_WIN_PATH) || !wide_path(mode, m, 16)) return NULL;
    return _wfopen(p, m);
}

int tc_file_remove(const char *path) {
    wchar_t p[TC_WIN_PATH];
    return wide_path(path, p, TC_WIN_PATH) ? _wremove(p) : -1;
}

int tc_file_seek(FILE *file, int64_t offset, int origin) {
    return file != NULL ? _fseeki64(file, offset, origin) : -1;
}

int64_t tc_file_tell(FILE *file) {
    return file != NULL ? _ftelli64(file) : -1;
}

tc_status tc_file_replace_atomic(const char *src, const char *dst) {
    wchar_t a[TC_WIN_PATH], b[TC_WIN_PATH];
    if (!wide_path(src, a, TC_WIN_PATH) || !wide_path(dst, b, TC_WIN_PATH) ||
        !a[0] || !b[0]) return TC_ERR_INVALID;
    if (!MoveFileExW(a, b, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        return win_status(GetLastError());
    return TC_OK;
}

tc_status tc_dir_ensure(const char *path) {
    wchar_t p[TC_WIN_PATH];
    size_t i, n;
    if (!wide_path(path, p, TC_WIN_PATH) || !p[0]) return TC_ERR_INVALID;
    n = wcslen(p);
    for (i = 0; i < n; i++) if (p[i] == L'\\') p[i] = L'/';
    for (i = 1; i <= n; i++) {
        wchar_t saved;
        DWORD e, attrs;
        if (i != n && p[i] != L'/') continue;
        if (i == 2 && p[1] == L':') continue;
        if (i == 1 && p[0] == L'/') continue;
        /* UNC paths start at the share, which already exists. */
        if (p[0] == L'/' && p[1] == L'/') {
            size_t slashes = 0, j;
            for (j = 2; j < i; j++) if (p[j] == L'/') slashes++;
            if (slashes < 1) continue;
        }
        saved = p[i]; p[i] = 0;
        if (!CreateDirectoryW(p, NULL)) {
            e = GetLastError();
            attrs = GetFileAttributesW(p);
            if (e != ERROR_ALREADY_EXISTS || attrs == INVALID_FILE_ATTRIBUTES ||
                !(attrs & FILE_ATTRIBUTE_DIRECTORY)) {
                p[i] = saved;
                return win_status(e);
            }
        }
        p[i] = saved;
    }
    return TC_OK;
}

int tc_path_exists(const char *path) {
    wchar_t p[TC_WIN_PATH];
    DWORD e;
    if (!wide_path(path, p, TC_WIN_PATH) || !p[0]) return TC_ERR_INVALID;
    if (GetFileAttributesW(p) != INVALID_FILE_ATTRIBUTES) return 1;
    e = GetLastError();
    return e == ERROR_FILE_NOT_FOUND || e == ERROR_PATH_NOT_FOUND ? 0 : win_status(e);
}

static tc_status app_dir(char *out, size_t cap) {
    wchar_t w[TC_WIN_PATH];
    char base[TC_WIN_PATH];
    DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", w, TC_WIN_PATH);
    int written;
    if (n == 0) return TC_ERR_NOT_FOUND;
    if (n >= TC_WIN_PATH || !utf8_path(w, base, TC_WIN_PATH)) return TC_ERR_OVERFLOW;
    if (out == NULL || cap == 0) return TC_ERR_INVALID;
    written = snprintf(out, cap, "%s/thoughtcrime", base);
    return written < 0 || (size_t)written >= cap ? TC_ERR_OVERFLOW : TC_OK;
}

tc_status tc_config_dir(char *out, size_t cap) { return app_dir(out, cap); }
tc_status tc_state_dir(char *out, size_t cap) { return app_dir(out, cap); }
tc_status tc_runtime_dir(char *out, size_t cap) { return app_dir(out, cap); }

tc_status tc_file_stat(const char *path, uint64_t *size, int64_t *mtime) {
    wchar_t p[TC_WIN_PATH];
    WIN32_FILE_ATTRIBUTE_DATA a;
    if (!wide_path(path, p, TC_WIN_PATH) || !p[0]) return TC_ERR_INVALID;
    if (!GetFileAttributesExW(p, GetFileExInfoStandard, &a)) return win_status(GetLastError());
    if (a.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) return TC_ERR_INVALID;
    if (size != NULL) *size = ((uint64_t)a.nFileSizeHigh << 32) | a.nFileSizeLow;
    if (mtime != NULL) *mtime = file_seconds(a.ftLastWriteTime);
    return TC_OK;
}

typedef struct win_map {
    HANDLE file;
    HANDLE mapping;
} win_map;

tc_status tc_mmap_open_ro(const char *path, tc_mmap *out) {
    wchar_t p[TC_WIN_PATH];
    LARGE_INTEGER size;
    win_map *m;
    void *view;
    if (out == NULL || !wide_path(path, p, TC_WIN_PATH)) return TC_ERR_INVALID;
    memset(out, 0, sizeof(*out));
    m = (win_map *)calloc(1, sizeof(*m));
    if (m == NULL) return TC_ERR_NO_MEMORY;
    m->file = CreateFileW(p, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE,
                          NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (m->file == INVALID_HANDLE_VALUE) {
        tc_status st = win_status(GetLastError()); free(m); return st;
    }
    if (!GetFileSizeEx(m->file, &size) || size.QuadPart < 0 ||
        (uint64_t)size.QuadPart > SIZE_MAX) {
        CloseHandle(m->file); free(m); return TC_ERR_IO;
    }
    if (size.QuadPart == 0) { CloseHandle(m->file); free(m); return TC_OK; }
    m->mapping = CreateFileMappingW(m->file, NULL, PAGE_READONLY, 0, 0, NULL);
    if (m->mapping == NULL) { CloseHandle(m->file); free(m); return TC_ERR_IO; }
    view = MapViewOfFile(m->mapping, FILE_MAP_READ, 0, 0, 0);
    if (view == NULL) {
        CloseHandle(m->mapping); CloseHandle(m->file); free(m); return TC_ERR_IO;
    }
    out->data = (const uint8_t *)view;
    out->size = (size_t)size.QuadPart;
    out->handle = m;
    return TC_OK;
}

void tc_mmap_close(tc_mmap *map) {
    win_map *m;
    if (map == NULL) return;
    m = (win_map *)map->handle;
    if (m != NULL) {
        UnmapViewOfFile(map->data);
        CloseHandle(m->mapping); CloseHandle(m->file); free(m);
    }
    memset(map, 0, sizeof(*map));
}

static int compare_names(const void *a, const void *b) {
    return strcmp(*(const char *const *)a, *(const char *const *)b);
}

static tc_status walk_dir(const char *dir, tc_walk_cb cb, void *data) {
    char pattern[TC_WIN_PATH], **names = NULL;
    wchar_t w[TC_WIN_PATH];
    WIN32_FIND_DATAW entry;
    HANDLE search;
    size_t count = 0, cap = 0, i;
    tc_status st = TC_OK;
    int n = snprintf(pattern, sizeof(pattern), "%s/*", dir);
    if (n < 0 || (size_t)n >= sizeof(pattern) || !wide_path(pattern, w, TC_WIN_PATH))
        return TC_ERR_OVERFLOW;
    search = FindFirstFileW(w, &entry);
    if (search == INVALID_HANDLE_VALUE) {
        DWORD e = GetLastError();
        return e == ERROR_FILE_NOT_FOUND ? TC_OK : win_status(e);
    }
    do {
        char name[TC_WIN_PATH], *copy;
        char **next;
        size_t len;
        if (!wcscmp(entry.cFileName, L".") || !wcscmp(entry.cFileName, L"..") ||
            (entry.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) continue;
        if (!utf8_path(entry.cFileName, name, TC_WIN_PATH)) { st = TC_ERR_INVALID; break; }
        if (count == cap) {
            size_t new_cap = cap == 0 ? 16 : cap * 2;
            if (new_cap < cap || new_cap > SIZE_MAX / sizeof(*names)) {
                st = TC_ERR_OVERFLOW; break;
            }
            next = (char **)realloc(names, new_cap * sizeof(*names));
            if (next == NULL) { st = TC_ERR_NO_MEMORY; break; }
            names = next; cap = new_cap;
        }
        len = strlen(name) + 1;
        copy = (char *)malloc(len);
        if (copy == NULL) { st = TC_ERR_NO_MEMORY; break; }
        memcpy(copy, name, len); names[count++] = copy;
    } while (FindNextFileW(search, &entry));
    if (st == TC_OK && GetLastError() != ERROR_NO_MORE_FILES) st = win_status(GetLastError());
    FindClose(search);
    if (st == TC_OK && count > 1) qsort(names, count, sizeof(*names), compare_names);
    for (i = 0; st == TC_OK && i < count; i++) {
        uint64_t size;
        int64_t mtime;
        DWORD attr;
        n = snprintf(pattern, sizeof(pattern), "%s/%s", dir, names[i]);
        if (n < 0 || (size_t)n >= sizeof(pattern) || !wide_path(pattern, w, TC_WIN_PATH)) {
            st = TC_ERR_OVERFLOW; break;
        }
        attr = GetFileAttributesW(w);
        if (attr == INVALID_FILE_ATTRIBUTES || (attr & FILE_ATTRIBUTE_REPARSE_POINT)) continue;
        if (attr & FILE_ATTRIBUTE_DIRECTORY) st = walk_dir(pattern, cb, data);
        else if (tc_file_stat(pattern, &size, &mtime) == TC_OK) cb(pattern, size, mtime, data);
    }
    for (i = 0; i < count; i++) free(names[i]);
    free(names);
    return st;
}

tc_status tc_dir_walk(const char *root, tc_walk_cb cb, void *data) {
    if (root == NULL || !root[0] || cb == NULL) return TC_ERR_INVALID;
    return walk_dir(root, cb, data);
}

/* Integer handles keep Win32 HANDLE values out of the portable interface.
 * Each process owns its table. IPC is driven by overlapped I/O events.
 */
typedef struct win_slot {
    HANDLE handle;
    HANDLE event;
    OVERLAPPED *ov;
    int kind; /* 1 lock, 2 listener, 3 connection */
    int pending;
    int dead;
    DWORD count;
    DWORD offset;
    char buffer[4096];
    wchar_t pipe_name[128];
} win_slot;

static win_slot slots[TC_WIN_HANDLES];

static int slot_alloc(void) {
    int i;
    for (i = 0; i < TC_WIN_HANDLES; i++) {
        if (slots[i].kind == 0) {
            memset(&slots[i], 0, sizeof(slots[i]));
            slots[i].handle = INVALID_HANDLE_VALUE;
            return i;
        }
    }
    return -1;
}

static win_slot *slot_at(int fd, int kind) {
    if (fd < 0 || fd >= TC_WIN_HANDLES || slots[fd].kind != kind) return NULL;
    return &slots[fd];
}

static void slot_close(win_slot *s) {
    DWORD ignored;
    if (s->pending) {
        (void)CancelIoEx(s->handle, s->ov);
        (void)GetOverlappedResult(s->handle, s->ov, &ignored, TRUE);
    }
    if (s->handle != INVALID_HANDLE_VALUE && s->handle != NULL) CloseHandle(s->handle);
    if (s->event != NULL) CloseHandle(s->event);
    free(s->ov);
    memset(s, 0, sizeof(*s));
}

static int slot_event(win_slot *s) {
    s->event = CreateEventW(NULL, TRUE, FALSE, NULL);
    if (s->event == NULL) return 0;
    s->ov = (OVERLAPPED *)calloc(1, sizeof(*s->ov));
    if (s->ov == NULL) return 0;
    s->ov->hEvent = s->event;
    return 1;
}

tc_status tc_lock_acquire(const char *path, int *out) {
    wchar_t p[TC_WIN_PATH];
    HANDLE h;
    int fd;
    DWORD e;
    if (out == NULL || !wide_path(path, p, TC_WIN_PATH) || !p[0]) return TC_ERR_INVALID;
    h = CreateFileW(p, GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_ALWAYS,
                    FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) {
        e = GetLastError();
        return e == ERROR_SHARING_VIOLATION ? TC_ERR_EXISTS : win_status(e);
    }
    fd = slot_alloc();
    if (fd < 0) { CloseHandle(h); return TC_ERR_NO_MEMORY; }
    slots[fd].kind = 1;
    slots[fd].handle = h;
    *out = fd;
    return TC_OK;
}

void tc_lock_release(int fd, const char *path) {
    win_slot *s = slot_at(fd, 1);
    (void)path;
    /* Keep the lock file in place so a new owner cannot race a deletion. */
    if (s != NULL) slot_close(s);
}

static uint64_t name_hash(const char *s) {
    uint64_t hash = 14695981039346656037ULL;
    while (*s) {
        hash ^= (unsigned char)*s++;
        hash *= 1099511628211ULL;
    }
    return hash;
}

/* Restrict the pipe to the current user's SID and reject remote clients. */
static PSECURITY_DESCRIPTOR user_descriptor(void) {
    HANDLE token = NULL;
    TOKEN_USER *user = NULL;
    LPWSTR sid = NULL;
    PSECURITY_DESCRIPTOR sd = NULL;
    DWORD size = 0;
    wchar_t sddl[512];
    int n;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) return NULL;
    (void)GetTokenInformation(token, TokenUser, NULL, 0, &size);
    if (size == 0) goto done;
    user = (TOKEN_USER *)malloc(size);
    if (user == NULL || !GetTokenInformation(token, TokenUser, user, size, &size) ||
        !ConvertSidToStringSidW(user->User.Sid, &sid)) goto done;
    n = _snwprintf(sddl, sizeof(sddl) / sizeof(sddl[0]), L"D:P(A;;GA;;;%ls)", sid);
    if (n > 0 && (size_t)n < sizeof(sddl) / sizeof(sddl[0]))
        (void)ConvertStringSecurityDescriptorToSecurityDescriptorW(
            sddl, SDDL_REVISION_1, &sd, NULL);
done:
    if (sid != NULL) LocalFree(sid);
    free(user);
    CloseHandle(token);
    return sd;
}

static int pipe_name(const char *path, wchar_t *out, size_t cap) {
    char name[128];
    DWORD n;
    int written;
    if (path == NULL || !path[0]) return 0;
    /* The path normally includes the user's private LOCALAPPDATA directory. */
    written = snprintf(name, sizeof(name), "\\\\.\\pipe\\thoughtcrime-%016llx",
                       (unsigned long long)name_hash(path));
    if (written < 0 || (size_t)written >= sizeof(name)) return 0;
    n = (DWORD)cap;
    return MultiByteToWideChar(CP_UTF8, 0, name, -1, out, (int)n) > 0;
}

static int start_listener(win_slot *s, const wchar_t *name, int first) {
    SECURITY_ATTRIBUTES sa;
    PSECURITY_DESCRIPTOR sd = user_descriptor();
    DWORD flags = PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED;
    BOOL connected;
    DWORD e;
    if (sd == NULL) return 0;
    if (first) flags |= FILE_FLAG_FIRST_PIPE_INSTANCE;
    memset(&sa, 0, sizeof(sa));
    sa.nLength = sizeof(sa);
    sa.lpSecurityDescriptor = sd;
    s->handle = CreateNamedPipeW(name, flags,
        PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS,
        PIPE_UNLIMITED_INSTANCES, 4096, 4096, 0, &sa);
    LocalFree(sd);
    if (s->handle == INVALID_HANDLE_VALUE) return 0;
    if (!slot_event(s)) return 0;
    if (wcslen(name) >= sizeof(s->pipe_name) / sizeof(s->pipe_name[0])) return 0;
    memcpy(s->pipe_name, name, (wcslen(name) + 1) * sizeof(wchar_t));
    s->kind = 2;
    connected = ConnectNamedPipe(s->handle, s->ov);
    if (connected) { SetEvent(s->event); return 1; }
    e = GetLastError();
    if (e == ERROR_IO_PENDING) { s->pending = 1; return 1; }
    if (e == ERROR_PIPE_CONNECTED) { SetEvent(s->event); return 1; }
    return 0;
}

tc_status tc_ipc_listen(const char *path, int *out) {
    wchar_t name[128];
    int fd;
    if (out == NULL || !pipe_name(path, name, 128)) return TC_ERR_INVALID;
    fd = slot_alloc();
    if (fd < 0) return TC_ERR_NO_MEMORY;
    if (!start_listener(&slots[fd], name, 1)) {
        slot_close(&slots[fd]); return TC_ERR_IO;
    }
    *out = fd;
    return TC_OK;
}

int tc_ipc_accept(int fd) {
    win_slot *listener = slot_at(fd, 2);
    int client;
    DWORD transferred;
    HANDLE handle;
    if (listener == NULL) return -1;
    if (listener->pending) {
        if (!GetOverlappedResult(listener->handle, listener->ov, &transferred, TRUE))
            return -1;
        listener->pending = 0;
    }
    client = slot_alloc();
    if (client < 0) return -1;
    /* Keep the listener alive while creating the next pipe instance. */
    if (!start_listener(&slots[client], listener->pipe_name, 0)) {
        slot_close(&slots[client]); return -1;
    }
    handle = listener->handle;
    CloseHandle(listener->event);
    free(listener->ov);
    *listener = slots[client];
    memset(&slots[client], 0, sizeof(slots[client]));
    slots[client].handle = handle;
    slots[client].kind = 3;
    if (!slot_event(&slots[client])) { slot_close(&slots[client]); return -1; }
    return client;
}

int tc_ipc_connect(const char *path) {
    wchar_t name[128];
    HANDLE h;
    int fd;
    if (!pipe_name(path, name, 128)) return -1;
    h = CreateFileW(name, GENERIC_READ | GENERIC_WRITE, 0, NULL,
                    OPEN_EXISTING, FILE_FLAG_OVERLAPPED, NULL);
    if (h == INVALID_HANDLE_VALUE) return -1;
    fd = slot_alloc();
    if (fd < 0) { CloseHandle(h); return -1; }
    slots[fd].handle = h;
    slots[fd].kind = 3;
    if (!slot_event(&slots[fd])) { slot_close(&slots[fd]); return -1; }
    return fd;
}

void tc_ipc_close(int fd) {
    if (fd >= 0 && fd < TC_WIN_HANDLES &&
        (slots[fd].kind == 2 || slots[fd].kind == 3)) slot_close(&slots[fd]);
}

static void prepare_read(win_slot *s) {
    DWORD got = 0, e;
    if (s->dead || s->pending || s->offset < s->count) return;
    s->count = s->offset = 0;
    ResetEvent(s->event);
    memset(s->ov, 0, sizeof(*s->ov));
    s->ov->hEvent = s->event;
    if (ReadFile(s->handle, s->buffer, sizeof(s->buffer), &got, s->ov)) {
        s->count = got;
        if (got == 0) s->dead = 1;
    } else {
        e = GetLastError();
        if (e == ERROR_IO_PENDING) s->pending = 1;
        else s->dead = 1;
    }
}

int tc_ipc_read(int fd, char *buf, size_t cap) {
    win_slot *s = slot_at(fd, 3);
    DWORD got;
    size_t n;
    if (s == NULL || buf == NULL || cap == 0) return -1;
    prepare_read(s);
    if (s->pending) {
        if (!GetOverlappedResult(s->handle, s->ov, &got, TRUE)) {
            s->pending = 0; s->dead = 1; return 0;
        }
        s->pending = 0; s->count = got; s->offset = 0;
        if (got == 0) s->dead = 1;
    }
    if (s->dead) return 0;
    n = s->count - s->offset;
    if (n > cap) n = cap;
    memcpy(buf, s->buffer + s->offset, n);
    s->offset += (DWORD)n;
    return (int)n;
}

int tc_ipc_write_all(int fd, const char *buf, size_t len) {
    win_slot *s = slot_at(fd, 3);
    HANDLE event;
    size_t sent = 0;
    if (s == NULL || buf == NULL) return -1;
    event = CreateEventW(NULL, TRUE, FALSE, NULL);
    if (event == NULL) return -1;
    while (sent < len) {
        OVERLAPPED ov;
        DWORD wrote = 0;
        DWORD chunk = len - sent > 4096 ? 4096 : (DWORD)(len - sent);
        BOOL ok;
        memset(&ov, 0, sizeof(ov));
        ov.hEvent = event;
        ResetEvent(event);
        ok = WriteFile(s->handle, buf + sent, chunk, &wrote, &ov);
        if (!ok && GetLastError() == ERROR_IO_PENDING)
            ok = GetOverlappedResult(s->handle, &ov, &wrote, TRUE);
        if (!ok || wrote == 0) { CloseHandle(event); return -1; }
        sent += wrote;
    }
    CloseHandle(event);
    return 0;
}

int tc_ipc_wait_readable(const int *fds, int *ready, int count, int timeout_ms) {
    HANDLE events[MAXIMUM_WAIT_OBJECTS];
    int i, immediate = 0;
    DWORD result;
    if (fds == NULL || ready == NULL || count <= 0 || count > MAXIMUM_WAIT_OBJECTS)
        return -1;
    for (i = 0; i < count; i++) {
        win_slot *s;
        if (fds[i] < 0 || fds[i] >= TC_WIN_HANDLES) return -1;
        s = &slots[fds[i]];
        if (s->kind != 2 && s->kind != 3) return -1;
        ready[i] = 0;
        if (s->kind == 3) {
            prepare_read(s);
            if (s->dead || s->offset < s->count) {
                ready[i] = 1;
                immediate = 1;
            }
        }
        events[i] = s->event;
    }
    result = WaitForMultipleObjects((DWORD)count, events, FALSE,
                 immediate ? 0 : (timeout_ms < 0 ? INFINITE : (DWORD)timeout_ms));
    if (result == WAIT_FAILED) return -1;
    for (i = 0; i < count; i++) {
        if (WaitForSingleObject(events[i], 0) == WAIT_OBJECT_0) ready[i] = 1;
    }
    result = 0;
    for (i = 0; i < count; i++) if (ready[i]) result++;
    return (int)result;
}

void tc_ipc_unlink(const char *path) { (void)path; }

void tc_sleep_ms(unsigned int ms) { Sleep(ms); }

void tc_sibling_program(const char *name, char *out, size_t cap) {
    wchar_t self[TC_WIN_PATH], *slash;
    char dir[TC_WIN_PATH];
    DWORD n = GetModuleFileNameW(NULL, self, TC_WIN_PATH);
    (void)snprintf(out, cap, "%s.exe", name);
    if (n == 0 || n >= TC_WIN_PATH) return;
    slash = wcsrchr(self, L'\\');
    if (slash == NULL) return;
    *slash = L'\0';
    if (utf8_path(self, dir, sizeof(dir)))
        (void)snprintf(out, cap, "%s\\%s.exe", dir, name);
}

tc_status tc_spawn_detached(const char *const argv[], const char *log_path) {
    /* Arguments never contain quotes here (program paths and our options). */
    char line[TC_WIN_PATH];
    wchar_t wline[TC_WIN_PATH];
    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    size_t pos = 0;
    int i;
    (void)log_path;
    if (argv == NULL || argv[0] == NULL) return TC_ERR_INVALID;
    for (i = 0; argv[i] != NULL; i++) {
        int n = snprintf(line + pos, sizeof(line) - pos, "%s\"%s\"",
                         i ? " " : "", argv[i]);
        if (n < 0 || (size_t)n >= sizeof(line) - pos) return TC_ERR_OVERFLOW;
        pos += (size_t)n;
    }
    if (!wide_path(line, wline, TC_WIN_PATH)) return TC_ERR_INVALID;
    memset(&si, 0, sizeof(si));
    si.cb = sizeof(si);
    if (!CreateProcessW(NULL, wline, NULL, NULL, FALSE,
                        DETACHED_PROCESS | CREATE_NEW_PROCESS_GROUP,
                        NULL, NULL, &si, &pi))
        return win_status(GetLastError());
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return TC_OK;
}

int tc_quit_signal_fd(void) { return -1; }

#define TC_TRAY_MSG (WM_APP + 1)
struct tc_tray {
    HANDLE thread, ready;
    HWND window;
    wchar_t pipe[128];
    UINT taskbar_created;
    int ok;
};
static const wchar_t *const tray_labels[] = {
    L"Play / Pause", L"Next", L"Previous", L"Open Thoughtcrime", L"Quit daemon"
};
static const char *const tray_commands[] = {
    "TOGGLE\n", "NEXT\n", "PREV\n", "@open", "QUIT\n"
};

static void tray_icon(struct tc_tray *t, DWORD op) {
    NOTIFYICONDATAW d;
    memset(&d, 0, sizeof(d));
    d.cbSize = sizeof(d);
    d.hWnd = t->window;
    d.uID = 1;
    d.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    d.uCallbackMessage = TC_TRAY_MSG;
    d.hIcon = LoadIconW(NULL, (LPCWSTR)IDI_APPLICATION);
    wcscpy(d.szTip, L"Thoughtcrime");
    (void)Shell_NotifyIconW(op, &d);
}

static void tray_run(struct tc_tray *t, int item) {
    if (item < 0 || item > 4) return;
    if (tray_commands[item][0] == '@') {
        char path[TC_WIN_PATH];
        const char *argv[2];
        tc_sibling_program("tpd", path, sizeof(path));
        argv[0] = path;
        argv[1] = NULL;
        (void)tc_spawn_detached(argv, NULL);
    } else {
        /* A private client: the slot table belongs to the daemon thread.
         * CallNamedPipe would need a message pipe; ours carries bytes. */
        char reply[512];
        DWORD n = 0;
        HANDLE h;
        if (!WaitNamedPipeW(t->pipe, 2000)) return;
        h = CreateFileW(t->pipe, GENERIC_READ | GENERIC_WRITE, 0, NULL,
                        OPEN_EXISTING, 0, NULL);
        if (h == INVALID_HANDLE_VALUE) return;
        if (WriteFile(h, tray_commands[item],
                      (DWORD)strlen(tray_commands[item]), &n, NULL))
            (void)ReadFile(h, reply, sizeof(reply), &n, NULL);
        CloseHandle(h);
    }
}

static LRESULT CALLBACK tray_proc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    struct tc_tray *t = (struct tc_tray *)GetWindowLongPtrW(w, GWLP_USERDATA);
    if (msg == WM_CREATE) {
        SetWindowLongPtrW(w, GWLP_USERDATA,
                          (LONG_PTR)((CREATESTRUCTW *)lp)->lpCreateParams);
        return 0;
    }
    if (t != NULL && msg == t->taskbar_created) tray_icon(t, NIM_ADD);
    if (t != NULL && msg == TC_TRAY_MSG) {
        if (LOWORD(lp) == WM_LBUTTONUP) tray_run(t, 3);
        if (LOWORD(lp) == WM_RBUTTONUP) {
            HMENU menu = CreatePopupMenu();
            POINT p;
            int i, choice;
            for (i = 0; menu != NULL && i < 5; i++)
                AppendMenuW(menu, MF_STRING, (UINT_PTR)i + 1, tray_labels[i]);
            GetCursorPos(&p);
            SetForegroundWindow(w);
            choice = (int)TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY,
                                         p.x, p.y, 0, w, NULL);
            DestroyMenu(menu);
            tray_run(t, choice - 1);
        }
        return 0;
    }
    if (msg == WM_CLOSE) { DestroyWindow(w); return 0; }
    if (msg == WM_DESTROY) { PostQuitMessage(0); return 0; }
    return DefWindowProcW(w, msg, wp, lp);
}

static DWORD WINAPI tray_thread(LPVOID arg) {
    struct tc_tray *t = (struct tc_tray *)arg;
    WNDCLASSW wc;
    MSG msg;
    memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc = tray_proc;
    wc.hInstance = GetModuleHandleW(NULL);
    wc.lpszClassName = L"ThoughtcrimeTray";
    RegisterClassW(&wc);
    t->taskbar_created = RegisterWindowMessageW(L"TaskbarCreated");
    t->window = CreateWindowW(wc.lpszClassName, L"", 0, 0, 0, 0, 0, NULL, NULL,
                              wc.hInstance, t);
    t->ok = t->window != NULL;
    if (t->ok) tray_icon(t, NIM_ADD);
    SetEvent(t->ready);
    if (!t->ok) return 1;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    tray_icon(t, NIM_DELETE);
    return 0;
}

tc_tray *tc_tray_open(const char *ipc_path) {
    struct tc_tray *t = (struct tc_tray *)calloc(1, sizeof(*t));
    if (t == NULL || !pipe_name(ipc_path, t->pipe, 128)) { free(t); return NULL; }
    t->ready = CreateEventW(NULL, TRUE, FALSE, NULL);
    if (t->ready != NULL) t->thread = CreateThread(NULL, 0, tray_thread, t, 0, NULL);
    if (t->thread != NULL) WaitForSingleObject(t->ready, 5000);
    if (!t->ok) { tc_tray_close(t); return NULL; }
    return t;
}

int tc_tray_fd(const tc_tray *t) { (void)t; return -1; }
const char *tc_tray_dispatch(tc_tray *t) { (void)t; return NULL; }

void tc_tray_close(tc_tray *t) {
    if (t == NULL) return;
    if (t->window != NULL) PostMessageW(t->window, WM_CLOSE, 0, 0);
    if (t->thread != NULL) {
        /* The thread may be waiting on us for a reply: do not wait forever. */
        if (WaitForSingleObject(t->thread, 3000) != WAIT_OBJECT_0) return;
        CloseHandle(t->thread);
    }
    if (t->ready != NULL) CloseHandle(t->ready);
    free(t);
}
