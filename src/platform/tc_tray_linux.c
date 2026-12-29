/* SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 */
/*
 * StatusNotifierItem tray with a com.canonical.dbusmenu menu.
 * libdbus is part of the desktop OS. It is loaded at run time, so it is
 * neither linked nor bundled, and without it there is simply no tray. The few
 * declarations below follow its stable ABI, so no headers are needed.
 */
#define _POSIX_C_SOURCE 200809L
#include "platform/tc_platform.h"

#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

typedef struct DBusConnection DBusConnection;
typedef struct DBusMessage DBusMessage;
/* Opaque storage, larger than libdbus's DBusMessageIter and DBusError. */
typedef union { void *p[16]; long l[16]; } iter_t;
typedef union { void *p[8]; const char *name; } error_t_;

#define DB(ret, name, args) static ret (*name) args;
#define DB_LIST \
    DB(void, dbus_error_init, (error_t_ *)) \
    DB(void, dbus_error_free, (error_t_ *)) \
    DB(DBusConnection *, dbus_bus_get_private, (int, error_t_ *)) \
    DB(void, dbus_connection_set_exit_on_disconnect, (DBusConnection *, unsigned int)) \
    DB(int, dbus_bus_request_name, (DBusConnection *, const char *, unsigned int, error_t_ *)) \
    DB(void, dbus_bus_add_match, (DBusConnection *, const char *, error_t_ *)) \
    DB(unsigned int, dbus_connection_get_unix_fd, (DBusConnection *, int *)) \
    DB(unsigned int, dbus_connection_read_write, (DBusConnection *, int)) \
    DB(DBusMessage *, dbus_connection_pop_message, (DBusConnection *)) \
    DB(unsigned int, dbus_connection_send, (DBusConnection *, DBusMessage *, uint32_t *)) \
    DB(void, dbus_connection_flush, (DBusConnection *)) \
    DB(void, dbus_connection_close, (DBusConnection *)) \
    DB(void, dbus_connection_unref, (DBusConnection *)) \
    DB(unsigned int, dbus_message_is_signal, (DBusMessage *, const char *, const char *)) \
    DB(int, dbus_message_get_type, (DBusMessage *)) \
    DB(DBusMessage *, dbus_message_new_method_call, (const char *, const char *, const char *, const char *)) \
    DB(DBusMessage *, dbus_message_new_method_return, (DBusMessage *)) \
    DB(DBusMessage *, dbus_message_new_error, (DBusMessage *, const char *, const char *)) \
    DB(const char *, dbus_message_get_interface, (DBusMessage *)) \
    DB(const char *, dbus_message_get_member, (DBusMessage *)) \
    DB(unsigned int, dbus_message_iter_init, (DBusMessage *, iter_t *)) \
    DB(void, dbus_message_iter_init_append, (DBusMessage *, iter_t *)) \
    DB(unsigned int, dbus_message_iter_append_basic, (iter_t *, int, const void *)) \
    DB(unsigned int, dbus_message_iter_open_container, (iter_t *, int, const char *, iter_t *)) \
    DB(unsigned int, dbus_message_iter_close_container, (iter_t *, iter_t *)) \
    DB(unsigned int, dbus_message_iter_append_fixed_array, (iter_t *, int, const void *, int)) \
    DB(int, dbus_message_iter_get_arg_type, (iter_t *)) \
    DB(void, dbus_message_iter_get_basic, (iter_t *, void *)) \
    DB(unsigned int, dbus_message_iter_next, (iter_t *)) \
    DB(void, dbus_message_unref, (DBusMessage *))
DB_LIST
#undef DB

#define SNI "org.kde.StatusNotifierItem"
#define MENU "com.canonical.dbusmenu"
#define ITEMS 5
static const char *const labels[ITEMS] = {
    "Play / Pause", "Next", "Previous", "Open Thoughtcrime", "Quit daemon"
};
static const char *const commands[ITEMS] = {
    "TOGGLE", "NEXT", "PREV", "@open", "QUIT"
};

struct tc_tray {
    DBusConnection *bus;
    int fd;
    char name[64];
};

static int load(void) {
    void *lib;
    lib = dlopen("libdbus-1.so.3", RTLD_NOW | RTLD_LOCAL);
    if (lib == NULL) return 0;
#define DB(ret, name, args) \
    *(void **)(&name) = dlsym(lib, #name); \
    if (name == NULL) return 0;
    DB_LIST
#undef DB
    return 1;
}

static void put_str(iter_t *it, int type, const char *s) {
    dbus_message_iter_append_basic(it, type, &s);
}

static void put_int(iter_t *it, int type, int32_t v) {
    dbus_message_iter_append_basic(it, type, &v);
}

/* Appends {key: variant(value)} to an a{sv} array; type is 's', 'o', 'b', 'u' or 'i'. */
static void entry(iter_t *arr, const char *key, int type, const char *s, int32_t v) {
    iter_t e, var;
    char sig[2];
    sig[0] = (char)type;
    sig[1] = '\0';
    dbus_message_iter_open_container(arr, 'e', NULL, &e);
    put_str(&e, 's', key);
    dbus_message_iter_open_container(&e, 'v', sig, &var);
    if (s != NULL) put_str(&var, type, s);
    else put_int(&var, type, v);
    dbus_message_iter_close_container(&e, &var);
    dbus_message_iter_close_container(arr, &e);
}

/* Drawn here so the icon works even when no icon theme entry is installed. */
static void icon_entry(iter_t *arr) {
    enum { N = 22 };
    unsigned char px[N * N * 4];
    iter_t e, var, list, item, bytes;
    const unsigned char *data = px;
    int x, y;
    for (y = 0; y < N; y++) {
        for (x = 0; x < N; x++) {
            unsigned char *p = &px[(y * N + x) * 4];
            int bar = (y >= 5 && y <= 7 && x >= 5 && x <= 16) ||
                      (y >= 8 && y <= 17 && x >= 9 && x <= 12);
            p[0] = 0xFF;                       /* network-order ARGB */
            p[1] = bar ? 0xDD : 0x2F;
            p[2] = bar ? 0xE3 : 0x66;
            p[3] = bar ? 0xEE : 0xC8;
        }
    }
    dbus_message_iter_open_container(arr, 'e', NULL, &e);
    put_str(&e, 's', "IconPixmap");
    dbus_message_iter_open_container(&e, 'v', "a(iiay)", &var);
    dbus_message_iter_open_container(&var, 'a', "(iiay)", &list);
    dbus_message_iter_open_container(&list, 'r', NULL, &item);
    put_int(&item, 'i', N);
    put_int(&item, 'i', N);
    dbus_message_iter_open_container(&item, 'a', "y", &bytes);
    dbus_message_iter_append_fixed_array(&bytes, 'y', &data, (int)sizeof(px));
    dbus_message_iter_close_container(&item, &bytes);
    dbus_message_iter_close_container(&list, &item);
    dbus_message_iter_close_container(&var, &list);
    dbus_message_iter_close_container(&e, &var);
    dbus_message_iter_close_container(arr, &e);
}

static void all_props(iter_t *arr, const char *iface) {
    if (strcmp(iface, SNI) == 0) {
        entry(arr, "Category", 's', "ApplicationStatus", 0);
        entry(arr, "Id", 's', "thoughtcrime", 0);
        entry(arr, "Title", 's', "Thoughtcrime", 0);
        entry(arr, "Status", 's', "Active", 0);
        entry(arr, "IconName", 's', "", 0);
        entry(arr, "ItemIsMenu", 'b', NULL, 0);
        entry(arr, "Menu", 'o', "/MenuBar", 0);
        icon_entry(arr);
    } else if (strcmp(iface, MENU) == 0) {
        entry(arr, "Version", 'u', NULL, 3);
        entry(arr, "Status", 's', "normal", 0);
    }
}

/* Menu item properties as a{sv}; id 0 is the root. */
static void item_props(iter_t *parent, int id) {
    iter_t arr;
    dbus_message_iter_open_container(parent, 'a', "{sv}", &arr);
    if (id == 0) entry(&arr, "children-display", 's', "submenu", 0);
    else entry(&arr, "label", 's', labels[id - 1], 0);
    dbus_message_iter_close_container(parent, &arr);
}

static void layout(iter_t *parent, int id, int depth) {
    iter_t st, children;
    dbus_message_iter_open_container(parent, 'r', NULL, &st);
    put_int(&st, 'i', id);
    item_props(&st, id);
    dbus_message_iter_open_container(&st, 'a', "v", &children);
    if (id == 0 && depth != 0) {
        int i;
        for (i = 1; i <= ITEMS; i++) {
            iter_t var;
            dbus_message_iter_open_container(&children, 'v', "(ia{sv}av)", &var);
            layout(&var, i, 0);
            dbus_message_iter_close_container(&children, &var);
        }
    }
    dbus_message_iter_close_container(&st, &children);
    dbus_message_iter_close_container(parent, &st);
}

static void register_item(struct tc_tray *t) {
    DBusMessage *m = dbus_message_new_method_call(
        "org.kde.StatusNotifierWatcher", "/StatusNotifierWatcher",
        "org.kde.StatusNotifierWatcher", "RegisterStatusNotifierItem");
    iter_t it;
    if (m == NULL) return;
    dbus_message_iter_init_append(m, &it);
    put_str(&it, 's', t->name);
    dbus_connection_send(t->bus, m, NULL); /* no watcher: error is ignored */
    dbus_message_unref(m);
    dbus_connection_flush(t->bus);
}

/* Reads the menu item id and event name of one (isvu) click. */
static const char *clicked(iter_t *it) {
    int32_t id = 0;
    const char *event = "";
    if (dbus_message_iter_get_arg_type(it) != 'i') return NULL;
    dbus_message_iter_get_basic(it, &id);
    dbus_message_iter_next(it);
    if (dbus_message_iter_get_arg_type(it) != 's') return NULL;
    dbus_message_iter_get_basic(it, &event);
    return (strcmp(event, "clicked") == 0 && id >= 1 && id <= ITEMS)
               ? commands[id - 1] : NULL;
}

static const char *handle(struct tc_tray *t, DBusMessage *m) {
    const char *iface = dbus_message_get_interface(m);
    const char *member = dbus_message_get_member(m);
    const char *command = NULL, *arg = "";
    iter_t in, out, a, b;
    DBusMessage *r;
    int has_arg;

    if (dbus_message_is_signal(m, "org.freedesktop.DBus", "NameOwnerChanged")) {
        register_item(t);
        return NULL;
    }
    if (dbus_message_get_type(m) != 1 || member == NULL) return NULL; /* calls */
    if (iface == NULL) iface = "";
    has_arg = dbus_message_iter_init(m, &in) != 0;
    r = dbus_message_new_method_return(m);
    if (r == NULL) return NULL;
    dbus_message_iter_init_append(r, &out);

    if (strcmp(member, "GetAll") == 0 && has_arg) {
        dbus_message_iter_get_basic(&in, &arg);
        dbus_message_iter_open_container(&out, 'a', "{sv}", &a);
        all_props(&a, arg);
        dbus_message_iter_close_container(&out, &a);
    } else if (strcmp(member, "Introspect") == 0) {
        put_str(&out, 's',
                "<node><interface name='" SNI "'/>"
                "<interface name='" MENU "'/></node>");
    } else if (strcmp(member, "Activate") == 0) {
        command = "@open";
    } else if (strcmp(member, "SecondaryActivate") == 0) {
        command = "TOGGLE";
    } else if (strcmp(member, "ContextMenu") == 0 ||
               strcmp(member, "Scroll") == 0) {
        /* The host draws the menu itself. */
    } else if (strcmp(member, "GetLayout") == 0 && has_arg) {
        int32_t parent = 0, depth = -1;
        uint32_t revision = 1;
        dbus_message_iter_get_basic(&in, &parent);
        if (dbus_message_iter_next(&in)) dbus_message_iter_get_basic(&in, &depth);
        if (parent < 0 || parent > ITEMS) parent = 0;
        dbus_message_iter_append_basic(&out, 'u', &revision);
        layout(&out, parent, depth);
    } else if (strcmp(member, "GetGroupProperties") == 0) {
        int i;
        dbus_message_iter_open_container(&out, 'a', "(ia{sv})", &a);
        for (i = 0; i <= ITEMS; i++) {
            dbus_message_iter_open_container(&a, 'r', NULL, &b);
            put_int(&b, 'i', i);
            item_props(&b, i);
            dbus_message_iter_close_container(&a, &b);
        }
        dbus_message_iter_close_container(&out, &a);
    } else if (strcmp(member, "AboutToShow") == 0) {
        put_int(&out, 'b', 0);
    } else if (strcmp(member, "Event") == 0 && has_arg) {
        command = clicked(&in);
    } else {
        dbus_message_unref(r);
        r = dbus_message_new_error(m, "org.freedesktop.DBus.Error.UnknownMethod",
                                   "unknown method");
    }
    if (r != NULL) {
        dbus_connection_send(t->bus, r, NULL);
        dbus_message_unref(r);
        dbus_connection_flush(t->bus);
    }
    return command;
}

tc_tray *tc_tray_open(const char *ipc_path) {
    struct tc_tray *t;
    error_t_ err;
    (void)ipc_path;
    if (getenv("DBUS_SESSION_BUS_ADDRESS") == NULL &&
        getenv("XDG_RUNTIME_DIR") == NULL) return NULL;
    t = (struct tc_tray *)calloc(1, sizeof(*t));
    if (t == NULL) return NULL;
    if (!load()) { tc_tray_close(t); return NULL; }
    dbus_error_init(&err);
    t->bus = dbus_bus_get_private(0, &err); /* session bus */
    dbus_error_free(&err);
    if (t->bus == NULL) { tc_tray_close(t); return NULL; }
    dbus_connection_set_exit_on_disconnect(t->bus, 0);
    (void)snprintf(t->name, sizeof(t->name), SNI "-%ld-1", (long)getpid());
    (void)dbus_bus_request_name(t->bus, t->name, 4, NULL);
    dbus_bus_add_match(t->bus,
        "type='signal',sender='org.freedesktop.DBus',member='NameOwnerChanged',"
        "arg0='org.kde.StatusNotifierWatcher'", NULL);
    if (!dbus_connection_get_unix_fd(t->bus, &t->fd)) {
        tc_tray_close(t);
        return NULL;
    }
    register_item(t);
    return t;
}

int tc_tray_fd(const tc_tray *t) { return t ? t->fd : -1; }

const char *tc_tray_dispatch(tc_tray *t) {
    DBusMessage *m;
    if (t == NULL || t->bus == NULL) return NULL;
    if (!dbus_connection_read_write(t->bus, 0)) t->fd = -1; /* bus is gone */
    while ((m = dbus_connection_pop_message(t->bus)) != NULL) {
        const char *command = handle(t, m);
        dbus_message_unref(m);
        if (command != NULL) return command;
    }
    return NULL;
}

void tc_tray_close(tc_tray *t) {
    if (t == NULL) return;
    if (t->bus != NULL) {
        dbus_connection_close(t->bus);
        dbus_connection_unref(t->bus);
    }
    /* libdbus keeps process-wide state, so it is never dlclosed. */
    free(t);
}
