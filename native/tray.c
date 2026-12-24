/*
 * The D-Bus half of the tray icon: a StatusNotifierItem and its com.canonical.dbusmenu over
 * libdbus. It holds what Blood last told it to show, answers the host from that, and reports
 * what happened as event codes. What to show and what a click does is decided in tray.blood.
 *
 * One thread only: every call comes from the daemon's main thread.
 */
#include <errno.h>
#include <poll.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <dbus/dbus.h>

#define SNI_PATH "/StatusNotifierItem"
#define MENU_PATH "/MenuBar"
#define SNI_IFACE "org.kde.StatusNotifierItem"
#define MENU_IFACE "com.canonical.dbusmenu"
#define PROPS_IFACE "org.freedesktop.DBus.Properties"
#define WATCHER "org.kde.StatusNotifierWatcher"
#define WATCHER_PATH "/StatusNotifierWatcher"

/* Event codes of slug_tray_next; tray_host.blood has the same numbers. */
enum {
    SLUG_GONE = -1,
    SLUG_NONE = 0,
    SLUG_ACTIVATE = 1,
    SLUG_CLICKED = 2,
    SLUG_WATCHER = 3,
    SLUG_REGISTERED = 4,
    SLUG_REFUSED = 5,
};

#define MAX_ITEMS 16

struct item {
    int32_t id;
    int separator;
    int enabled;
    char label[96];
};

struct menu {
    int count;
    struct item items[MAX_ITEMS];
};

struct tray {
    DBusConnection *bus;
    char name[64];
    char theme_path[512];
    char status[32];
    char icon[64];
    char tooltip[1024];
    struct menu menu, staged;
    dbus_uint32_t revision;
    dbus_uint32_t register_serial;
    int32_t clicked;
};

/* Copies a Blood string, cut at a character boundary when it does not fit. */
static void slug_set_str(char *to, size_t cap, const uint8_t *from, size_t len) {
    size_t n = len < cap - 1 ? len : cap - 1;
    while (n > 0 && n < len && (from[n] & 0xc0) == 0x80)
        n--;
    if (n > 0)
        memcpy(to, from, n);
    to[n] = '\0';
    /* libdbus aborts on invalid UTF-8. */
    if (!dbus_validate_utf8(to, NULL))
        to[0] = '\0';
}

/* Writes what it can without blocking; the rest goes out on a later call. */
static void push_out(struct tray *t) {
    for (int i = 0; i < 4 && dbus_connection_has_messages_to_send(t->bus); i++)
        if (!dbus_connection_read_write(t->bus, 0))
            break;
}

static void send_and_unref(struct tray *t, DBusMessage *message) {
    if (message == NULL)
        return;
    dbus_connection_send(t->bus, message, NULL);
    dbus_message_unref(message);
}

static void emit(struct tray *t, const char *path, const char *iface, const char *member,
                 int first_type, ...) {
    DBusMessage *signal = dbus_message_new_signal(path, iface, member);
    if (signal == NULL)
        return;
    if (first_type != DBUS_TYPE_INVALID) {
        va_list args;
        va_start(args, first_type);
        dbus_message_append_args_valist(signal, first_type, args);
        va_end(args);
    }
    send_and_unref(t, signal);
}

/* ---- connection ---------------------------------------------------------------------------- */

void slug_tray_close(int64_t handle);

/* Returns a handle, or 0 when there is no session bus. */
int64_t slug_tray_open(const uint8_t *theme_path, size_t theme_len) {
    DBusError error;
    dbus_error_init(&error);
    DBusConnection *bus = dbus_bus_get_private(DBUS_BUS_SESSION, &error);
    if (bus == NULL) {
        dbus_error_free(&error);
        return 0;
    }
    /* libdbus would otherwise end the daemon when the bus goes away. */
    dbus_connection_set_exit_on_disconnect(bus, FALSE);

    struct tray *t = calloc(1, sizeof *t);
    if (t == NULL) {
        dbus_connection_close(bus);
        dbus_connection_unref(bus);
        return 0;
    }
    t->bus = bus;
    t->revision = 1;
    slug_set_str(t->theme_path, sizeof t->theme_path, theme_path, theme_len);
    strcpy(t->status, "Active");

    snprintf(t->name, sizeof t->name, "org.kde.StatusNotifierItem-%ld-1", (long)getpid());
    if (dbus_bus_request_name(bus, t->name, DBUS_NAME_FLAG_DO_NOT_QUEUE, &error) !=
        DBUS_REQUEST_NAME_REPLY_PRIMARY_OWNER) {
        dbus_error_free(&error);
        slug_tray_close((int64_t)(intptr_t)t);
        return 0;
    }
    /* A NULL error sends the match without waiting for an answer. */
    dbus_bus_add_match(bus,
                       "type='signal',sender='org.freedesktop.DBus',"
                       "interface='org.freedesktop.DBus',member='NameOwnerChanged',"
                       "arg0='" WATCHER "'",
                       NULL);
    push_out(t);
    return (int64_t)(intptr_t)t;
}

void slug_tray_close(int64_t handle) {
    struct tray *t = (struct tray *)(intptr_t)handle;
    dbus_connection_close(t->bus);
    dbus_connection_unref(t->bus);
    free(t);
}

int32_t slug_tray_fd(int64_t handle) {
    struct tray *t = (struct tray *)(intptr_t)handle;
    int fd = -1;
    return dbus_connection_get_unix_fd(t->bus, &fd) ? fd : -1;
}

/* Asks the watcher to show us; the answer arrives as SLUG_REGISTERED or SLUG_REFUSED. */
void slug_tray_register(int64_t handle) {
    struct tray *t = (struct tray *)(intptr_t)handle;
    DBusMessage *call = dbus_message_new_method_call(WATCHER, WATCHER_PATH, WATCHER,
                                                     "RegisterStatusNotifierItem");
    if (call == NULL)
        return;
    const char *name = t->name;
    dbus_message_append_args(call, DBUS_TYPE_STRING, &name, DBUS_TYPE_INVALID);
    dbus_message_set_auto_start(call, FALSE);
    dbus_connection_send(t->bus, call, &t->register_serial);
    dbus_message_unref(call);
    push_out(t);
}

/* ---- what to show -------------------------------------------------------------------------- */

void slug_tray_set(int64_t handle, const uint8_t *status, size_t status_len, const uint8_t *icon,
                   size_t icon_len, const uint8_t *tooltip, size_t tooltip_len) {
    struct tray *t = (struct tray *)(intptr_t)handle;
    char new_status[sizeof t->status], new_icon[sizeof t->icon], new_tooltip[sizeof t->tooltip];
    slug_set_str(new_status, sizeof new_status, status, status_len);
    slug_set_str(new_icon, sizeof new_icon, icon, icon_len);
    slug_set_str(new_tooltip, sizeof new_tooltip, tooltip, tooltip_len);

    if (strcmp(new_icon, t->icon) != 0) {
        strcpy(t->icon, new_icon);
        emit(t, SNI_PATH, SNI_IFACE, "NewIcon", DBUS_TYPE_INVALID);
        emit(t, SNI_PATH, SNI_IFACE, "NewAttentionIcon", DBUS_TYPE_INVALID);
    }
    if (strcmp(new_status, t->status) != 0) {
        strcpy(t->status, new_status);
        const char *value = t->status;
        emit(t, SNI_PATH, SNI_IFACE, "NewStatus", DBUS_TYPE_STRING, &value, DBUS_TYPE_INVALID);
    }
    if (strcmp(new_tooltip, t->tooltip) != 0) {
        strcpy(t->tooltip, new_tooltip);
        emit(t, SNI_PATH, SNI_IFACE, "NewToolTip", DBUS_TYPE_INVALID);
    }
    push_out(t);
}

void slug_tray_menu_clear(int64_t handle) {
    struct tray *t = (struct tray *)(intptr_t)handle;
    memset(&t->staged, 0, sizeof t->staged);
}

void slug_tray_menu_add(int64_t handle, int32_t id, const uint8_t *label, size_t label_len,
                        int32_t separator, int32_t enabled) {
    struct tray *t = (struct tray *)(intptr_t)handle;
    if (t->staged.count >= MAX_ITEMS)
        return;
    struct item *item = &t->staged.items[t->staged.count++];
    item->id = id;
    item->separator = separator;
    item->enabled = enabled;
    slug_set_str(item->label, sizeof item->label, label, label_len);
}

void slug_tray_menu_commit(int64_t handle) {
    struct tray *t = (struct tray *)(intptr_t)handle;
    /* Both were zeroed before filling, so equal menus are equal bytes. */
    if (memcmp(&t->menu, &t->staged, sizeof t->menu) == 0)
        return;
    memcpy(&t->menu, &t->staged, sizeof t->menu);
    t->revision++;
    dbus_int32_t parent = 0;
    emit(t, MENU_PATH, MENU_IFACE, "LayoutUpdated", DBUS_TYPE_UINT32, &t->revision,
         DBUS_TYPE_INT32, &parent, DBUS_TYPE_INVALID);
    push_out(t);
}

/* ---- marshalling --------------------------------------------------------------------------- */

static void put_variant(DBusMessageIter *to, int type, const void *value) {
    char signature[2] = {(char)type, '\0'};
    DBusMessageIter variant;
    dbus_message_iter_open_container(to, DBUS_TYPE_VARIANT, signature, &variant);
    dbus_message_iter_append_basic(&variant, type, value);
    dbus_message_iter_close_container(to, &variant);
}

/* One {sv} entry of an a{sv}. */
static void put_entry(DBusMessageIter *dict, const char *key, int type, const void *value) {
    DBusMessageIter entry;
    dbus_message_iter_open_container(dict, DBUS_TYPE_DICT_ENTRY, NULL, &entry);
    dbus_message_iter_append_basic(&entry, DBUS_TYPE_STRING, &key);
    put_variant(&entry, type, value);
    dbus_message_iter_close_container(dict, &entry);
}

/* The tooltip is (icon name, pixmaps, title, text). */
static void put_tooltip(struct tray *t, DBusMessageIter *to) {
    DBusMessageIter variant, tip, pixmaps;
    char title_buf[sizeof t->tooltip];
    const char *icon = "", *title = title_buf, *text = "";
    const char *newline = strchr(t->tooltip, '\n');
    size_t title_len = newline ? (size_t)(newline - t->tooltip) : strlen(t->tooltip);
    memcpy(title_buf, t->tooltip, title_len);
    title_buf[title_len] = '\0';
    if (newline) text = newline + 1;
    dbus_message_iter_open_container(to, DBUS_TYPE_VARIANT, "(sa(iiay)ss)", &variant);
    dbus_message_iter_open_container(&variant, DBUS_TYPE_STRUCT, NULL, &tip);
    dbus_message_iter_append_basic(&tip, DBUS_TYPE_STRING, &icon);
    dbus_message_iter_open_container(&tip, DBUS_TYPE_ARRAY, "(iiay)", &pixmaps);
    dbus_message_iter_close_container(&tip, &pixmaps);
    dbus_message_iter_append_basic(&tip, DBUS_TYPE_STRING, &title);
    dbus_message_iter_append_basic(&tip, DBUS_TYPE_STRING, &text);
    dbus_message_iter_close_container(&variant, &tip);
    dbus_message_iter_close_container(to, &variant);
}

static const char *const sni_properties[] = {
    "Category", "Id", "Title", "Status", "IconName", "IconThemePath", "AttentionIconName",
    "ToolTip", "ItemIsMenu", "Menu", NULL,
};
static const char *const menu_properties[] = {
    "Version", "TextDirection", "Status", "IconThemePath", NULL,
};

/* Appends the value of one property as a variant. */
static void put_property(struct tray *t, int is_menu, const char *name, DBusMessageIter *to) {
    const char *text = "";
    if (is_menu) {
        if (strcmp(name, "Version") == 0) {
            dbus_uint32_t version = 3;
            put_variant(to, DBUS_TYPE_UINT32, &version);
            return;
        }
        if (strcmp(name, "IconThemePath") == 0) {
            DBusMessageIter variant, array;
            dbus_message_iter_open_container(to, DBUS_TYPE_VARIANT, "as", &variant);
            dbus_message_iter_open_container(&variant, DBUS_TYPE_ARRAY, "s", &array);
            dbus_message_iter_close_container(&variant, &array);
            dbus_message_iter_close_container(to, &variant);
            return;
        }
        text = strcmp(name, "TextDirection") == 0 ? "ltr" : "normal";
    } else if (strcmp(name, "Category") == 0) {
        text = "ApplicationStatus";
    } else if (strcmp(name, "Id") == 0) {
        text = "slugtale";
    } else if (strcmp(name, "Title") == 0) {
        text = "Slugtale";
    } else if (strcmp(name, "Status") == 0) {
        text = t->status;
    } else if (strcmp(name, "IconName") == 0 || strcmp(name, "AttentionIconName") == 0) {
        text = t->icon;
    } else if (strcmp(name, "IconThemePath") == 0) {
        text = t->theme_path;
    } else if (strcmp(name, "ToolTip") == 0) {
        put_tooltip(t, to);
        return;
    } else if (strcmp(name, "ItemIsMenu") == 0) {
        dbus_bool_t no = FALSE;
        put_variant(to, DBUS_TYPE_BOOLEAN, &no);
        return;
    } else if (strcmp(name, "Menu") == 0) {
        text = MENU_PATH;
        put_variant(to, DBUS_TYPE_OBJECT_PATH, &text);
        return;
    }
    put_variant(to, DBUS_TYPE_STRING, &text);
}

static const struct item *find_item(const struct tray *t, int32_t id) {
    for (int i = 0; i < t->menu.count; i++)
        if (t->menu.items[i].id == id)
            return &t->menu.items[i];
    return NULL;
}

/* The a{sv} of one menu entry; `item` NULL is the root. */
static void put_item_properties(DBusMessageIter *to, const struct item *item) {
    DBusMessageIter dict;
    dbus_message_iter_open_container(to, DBUS_TYPE_ARRAY, "{sv}", &dict);
    if (item == NULL) {
        const char *submenu = "submenu";
        put_entry(&dict, "children-display", DBUS_TYPE_STRING, &submenu);
    } else if (item->separator) {
        const char *separator = "separator";
        put_entry(&dict, "type", DBUS_TYPE_STRING, &separator);
    } else {
        const char *label = item->label;
        dbus_bool_t enabled = item->enabled != 0, visible = TRUE;
        put_entry(&dict, "label", DBUS_TYPE_STRING, &label);
        put_entry(&dict, "enabled", DBUS_TYPE_BOOLEAN, &enabled);
        put_entry(&dict, "visible", DBUS_TYPE_BOOLEAN, &visible);
    }
    dbus_message_iter_close_container(to, &dict);
}

/* One (ia{sv}av) layout node, with its children when `deeper`. */
static void put_node(struct tray *t, DBusMessageIter *to, const struct item *item, int deeper) {
    DBusMessageIter node, children;
    dbus_int32_t id = item == NULL ? 0 : item->id;
    dbus_message_iter_open_container(to, DBUS_TYPE_STRUCT, NULL, &node);
    dbus_message_iter_append_basic(&node, DBUS_TYPE_INT32, &id);
    put_item_properties(&node, item);
    dbus_message_iter_open_container(&node, DBUS_TYPE_ARRAY, "v", &children);
    for (int i = 0; item == NULL && deeper && i < t->menu.count; i++) {
        DBusMessageIter variant;
        dbus_message_iter_open_container(&children, DBUS_TYPE_VARIANT, "(ia{sv}av)", &variant);
        put_node(t, &variant, &t->menu.items[i], 0);
        dbus_message_iter_close_container(&children, &variant);
    }
    dbus_message_iter_close_container(&node, &children);
    dbus_message_iter_close_container(to, &node);
}

/* ---- incoming ------------------------------------------------------------------------------ */

static const char introspect_sni[] =
    DBUS_INTROSPECT_1_0_XML_DOCTYPE_DECL_NODE
    "<node><interface name='" SNI_IFACE "'>"
    "<property name='Category' type='s' access='read'/>"
    "<property name='Id' type='s' access='read'/>"
    "<property name='Title' type='s' access='read'/>"
    "<property name='Status' type='s' access='read'/>"
    "<property name='IconName' type='s' access='read'/>"
    "<property name='IconThemePath' type='s' access='read'/>"
    "<property name='AttentionIconName' type='s' access='read'/>"
    "<property name='ToolTip' type='(sa(iiay)ss)' access='read'/>"
    "<property name='ItemIsMenu' type='b' access='read'/>"
    "<property name='Menu' type='o' access='read'/>"
    "<method name='Activate'><arg type='i' direction='in'/><arg type='i' direction='in'/></method>"
    "<method name='SecondaryActivate'><arg type='i' direction='in'/><arg type='i' direction='in'/></method>"
    "<method name='ContextMenu'><arg type='i' direction='in'/><arg type='i' direction='in'/></method>"
    "<method name='Scroll'><arg type='i' direction='in'/><arg type='s' direction='in'/></method>"
    "<signal name='NewIcon'/><signal name='NewAttentionIcon'/><signal name='NewToolTip'/>"
    "<signal name='NewStatus'><arg type='s'/></signal>"
    "</interface></node>";

static const char introspect_menu[] =
    DBUS_INTROSPECT_1_0_XML_DOCTYPE_DECL_NODE
    "<node><interface name='" MENU_IFACE "'>"
    "<property name='Version' type='u' access='read'/>"
    "<property name='TextDirection' type='s' access='read'/>"
    "<property name='Status' type='s' access='read'/>"
    "<property name='IconThemePath' type='as' access='read'/>"
    "<method name='GetLayout'><arg type='i' direction='in'/><arg type='i' direction='in'/>"
    "<arg type='as' direction='in'/><arg type='u' direction='out'/>"
    "<arg type='(ia{sv}av)' direction='out'/></method>"
    "<method name='GetGroupProperties'><arg type='ai' direction='in'/><arg type='as' direction='in'/>"
    "<arg type='a(ia{sv})' direction='out'/></method>"
    "<method name='GetProperty'><arg type='i' direction='in'/><arg type='s' direction='in'/>"
    "<arg type='v' direction='out'/></method>"
    "<method name='Event'><arg type='i' direction='in'/><arg type='s' direction='in'/>"
    "<arg type='v' direction='in'/><arg type='u' direction='in'/></method>"
    "<method name='EventGroup'><arg type='a(isvu)' direction='in'/><arg type='ai' direction='out'/></method>"
    "<method name='AboutToShow'><arg type='i' direction='in'/><arg type='b' direction='out'/></method>"
    "<method name='AboutToShowGroup'><arg type='ai' direction='in'/><arg type='ai' direction='out'/>"
    "<arg type='ai' direction='out'/></method>"
    "<signal name='LayoutUpdated'><arg type='u'/><arg type='i'/></signal>"
    "</interface></node>";

static void put_empty_ints(DBusMessageIter *to) {
    DBusMessageIter array;
    dbus_message_iter_open_container(to, DBUS_TYPE_ARRAY, "i", &array);
    dbus_message_iter_close_container(to, &array);
}

/* Notes a click on an enabled entry. */
static int clicked(struct tray *t, int32_t id, const char *event) {
    const struct item *item = find_item(t, id);
    if (strcmp(event, "clicked") != 0 || item == NULL || item->separator || !item->enabled)
        return SLUG_NONE;
    t->clicked = id;
    return SLUG_CLICKED;
}

/* Fills `reply` for a call to `member`, or returns NULL when we have no such method. */
static DBusMessage *answer(struct tray *t, DBusMessage *call, int *event) {
    const char *path = dbus_message_get_path(call);
    const char *iface = dbus_message_get_interface(call);
    const char *member = dbus_message_get_member(call);
    int is_menu = path != NULL && strcmp(path, MENU_PATH) == 0;
    if (path == NULL || member == NULL || (!is_menu && strcmp(path, SNI_PATH) != 0))
        return NULL;
    if (iface == NULL)
        iface = is_menu ? MENU_IFACE : SNI_IFACE;

    DBusMessage *reply = dbus_message_new_method_return(call);
    if (reply == NULL)
        return NULL;
    DBusMessageIter in, out;
    dbus_bool_t has_args = dbus_message_iter_init(call, &in);
    dbus_message_iter_init_append(reply, &out);

    if (strcmp(iface, "org.freedesktop.DBus.Peer") == 0 && strcmp(member, "Ping") == 0)
        return reply;
    if (strcmp(iface, "org.freedesktop.DBus.Introspectable") == 0 && strcmp(member, "Introspect") == 0) {
        const char *xml = is_menu ? introspect_menu : introspect_sni;
        dbus_message_iter_append_basic(&out, DBUS_TYPE_STRING, &xml);
        return reply;
    }
    if (strcmp(iface, PROPS_IFACE) == 0) {
        const char *const *names = is_menu ? menu_properties : sni_properties;
        const char *asked = NULL, *name = NULL;
        if (strcmp(member, "GetAll") == 0) {
            DBusMessageIter dict;
            dbus_message_iter_open_container(&out, DBUS_TYPE_ARRAY, "{sv}", &dict);
            for (int i = 0; names[i] != NULL; i++) {
                DBusMessageIter entry;
                dbus_message_iter_open_container(&dict, DBUS_TYPE_DICT_ENTRY, NULL, &entry);
                dbus_message_iter_append_basic(&entry, DBUS_TYPE_STRING, &names[i]);
                put_property(t, is_menu, names[i], &entry);
                dbus_message_iter_close_container(&dict, &entry);
            }
            dbus_message_iter_close_container(&out, &dict);
            return reply;
        }
        if (strcmp(member, "Get") == 0 &&
            dbus_message_get_args(call, NULL, DBUS_TYPE_STRING, &asked, DBUS_TYPE_STRING, &name,
                                  DBUS_TYPE_INVALID)) {
            for (int i = 0; names[i] != NULL; i++)
                if (strcmp(names[i], name) == 0) {
                    put_property(t, is_menu, name, &out);
                    return reply;
                }
        }
    } else if (!is_menu && strcmp(iface, SNI_IFACE) == 0) {
        if (strcmp(member, "Activate") == 0) {
            *event = SLUG_ACTIVATE;
            return reply;
        }
        if (strcmp(member, "SecondaryActivate") == 0 || strcmp(member, "ContextMenu") == 0 ||
            strcmp(member, "Scroll") == 0)
            return reply;
    } else if (is_menu && strcmp(iface, MENU_IFACE) == 0) {
        if (strcmp(member, "GetLayout") == 0) {
            dbus_int32_t parent = 0, depth = -1;
            if (has_args && dbus_message_iter_get_arg_type(&in) == DBUS_TYPE_INT32) {
                dbus_message_iter_get_basic(&in, &parent);
                if (dbus_message_iter_next(&in) && dbus_message_iter_get_arg_type(&in) == DBUS_TYPE_INT32)
                    dbus_message_iter_get_basic(&in, &depth);
            }
            const struct item *item = parent == 0 ? NULL : find_item(t, parent);
            if (parent == 0 || item != NULL) {
                dbus_message_iter_append_basic(&out, DBUS_TYPE_UINT32, &t->revision);
                put_node(t, &out, item, depth != 0);
                return reply;
            }
        } else if (strcmp(member, "GetGroupProperties") == 0 && has_args &&
                   dbus_message_iter_get_arg_type(&in) == DBUS_TYPE_ARRAY &&
                   dbus_message_iter_get_element_type(&in) == DBUS_TYPE_INT32) {
            DBusMessageIter ids, array;
            const dbus_int32_t *wanted = NULL;
            int count = 0;
            dbus_message_iter_recurse(&in, &ids);
            dbus_message_iter_get_fixed_array(&ids, &wanted, &count);
            dbus_message_iter_open_container(&out, DBUS_TYPE_ARRAY, "(ia{sv})", &array);
            /* The root, then each entry. No ids asks for everything. */
            for (int i = -1; i < t->menu.count; i++) {
                const struct item *item = i < 0 ? NULL : &t->menu.items[i];
                dbus_int32_t id = item == NULL ? 0 : item->id;
                int listed = count == 0;
                for (int k = 0; k < count; k++)
                    listed |= wanted[k] == id;
                if (!listed)
                    continue;
                DBusMessageIter node;
                dbus_message_iter_open_container(&array, DBUS_TYPE_STRUCT, NULL, &node);
                dbus_message_iter_append_basic(&node, DBUS_TYPE_INT32, &id);
                put_item_properties(&node, item);
                dbus_message_iter_close_container(&array, &node);
            }
            dbus_message_iter_close_container(&out, &array);
            return reply;
        } else if (strcmp(member, "GetProperty") == 0) {
            dbus_int32_t id = 0;
            const char *name = NULL;
            const struct item *item;
            if (dbus_message_get_args(call, NULL, DBUS_TYPE_INT32, &id, DBUS_TYPE_STRING, &name,
                                      DBUS_TYPE_INVALID) &&
                (item = find_item(t, id)) != NULL && strcmp(name, "label") == 0) {
                const char *label = item->label;
                put_variant(&out, DBUS_TYPE_STRING, &label);
                return reply;
            }
        } else if (strcmp(member, "Event") == 0 && has_args &&
                   dbus_message_iter_get_arg_type(&in) == DBUS_TYPE_INT32) {
            dbus_int32_t id = 0;
            const char *name = "";
            dbus_message_iter_get_basic(&in, &id);
            if (dbus_message_iter_next(&in) && dbus_message_iter_get_arg_type(&in) == DBUS_TYPE_STRING)
                dbus_message_iter_get_basic(&in, &name);
            *event = clicked(t, id, name);
            return reply;
        } else if (strcmp(member, "EventGroup") == 0 && has_args &&
                   dbus_message_iter_get_arg_type(&in) == DBUS_TYPE_ARRAY) {
            DBusMessageIter events;
            dbus_message_iter_recurse(&in, &events);
            while (dbus_message_iter_get_arg_type(&events) == DBUS_TYPE_STRUCT) {
                DBusMessageIter one;
                dbus_int32_t id = 0;
                const char *name = "";
                dbus_message_iter_recurse(&events, &one);
                if (dbus_message_iter_get_arg_type(&one) == DBUS_TYPE_INT32) {
                    dbus_message_iter_get_basic(&one, &id);
                    if (dbus_message_iter_next(&one) &&
                        dbus_message_iter_get_arg_type(&one) == DBUS_TYPE_STRING)
                        dbus_message_iter_get_basic(&one, &name);
                    /* A person clicks one entry at a time; the first click counts. */
                    if (*event == SLUG_NONE)
                        *event = clicked(t, id, name);
                }
                dbus_message_iter_next(&events);
            }
            put_empty_ints(&out);
            return reply;
        } else if (strcmp(member, "AboutToShow") == 0) {
            dbus_bool_t no = FALSE;
            dbus_message_iter_append_basic(&out, DBUS_TYPE_BOOLEAN, &no);
            return reply;
        } else if (strcmp(member, "AboutToShowGroup") == 0) {
            put_empty_ints(&out);
            put_empty_ints(&out);
            return reply;
        }
    }
    dbus_message_unref(reply);
    return NULL;
}

static int handle(struct tray *t, DBusMessage *message) {
    int event = SLUG_NONE;
    int type = dbus_message_get_type(message);
    if (type == DBUS_MESSAGE_TYPE_METHOD_CALL) {
        DBusMessage *reply = answer(t, message, &event);
        if (reply == NULL)
            reply = dbus_message_new_error(message, DBUS_ERROR_UNKNOWN_METHOD, "no such method or property");
        if (reply != NULL && dbus_message_get_no_reply(message))
            dbus_message_unref(reply);
        else
            send_and_unref(t, reply);
    } else if (t->register_serial != 0 && dbus_message_get_reply_serial(message) == t->register_serial) {
        t->register_serial = 0;
        event = type == DBUS_MESSAGE_TYPE_ERROR ? SLUG_REFUSED : SLUG_REGISTERED;
    } else if (dbus_message_is_signal(message, DBUS_INTERFACE_DBUS, "NameOwnerChanged") &&
               dbus_message_has_sender(message, DBUS_SERVICE_DBUS)) {
        const char *name = "", *old = "", *new = "";
        if (dbus_message_get_args(message, NULL, DBUS_TYPE_STRING, &name, DBUS_TYPE_STRING, &old,
                                  DBUS_TYPE_STRING, &new, DBUS_TYPE_INVALID) &&
            strcmp(name, WATCHER) == 0 && new[0] != '\0')
            event = SLUG_WATCHER;
    } else if (dbus_message_is_signal(message, DBUS_INTERFACE_LOCAL, "Disconnected")) {
        event = SLUG_GONE;
    }
    return event;
}

/* Answers what has arrived until something needs Blood's attention. Never blocks. */
int32_t slug_tray_next(int64_t handle_) {
    struct tray *t = (struct tray *)(intptr_t)handle_;
    for (;;) {
        dbus_connection_read_write(t->bus, 0);
        DBusMessage *message = dbus_connection_pop_message(t->bus);
        if (message == NULL) {
            push_out(t);
            return dbus_connection_get_is_connected(t->bus) ? SLUG_NONE : SLUG_GONE;
        }
        int event = handle(t, message);
        dbus_message_unref(message);
        if (event != SLUG_NONE) {
            push_out(t);
            return event;
        }
    }
}

int32_t slug_tray_clicked(int64_t handle) {
    return ((struct tray *)(intptr_t)handle)->clicked;
}

/*
 * poll(2) for reading over raw descriptors; negative ones are skipped. Returns a bit per ready
 * descriptor. std.sys.Poll only takes descriptors it owns, which libdbus's is not.
 */
uint64_t slug_poll(const int32_t *fds, size_t count, int32_t timeout_ms) {
    struct pollfd set[8];
    if (count > 8)
        count = 8;
    for (size_t i = 0; i < count; i++)
        set[i] = (struct pollfd){.fd = fds[i], .events = POLLIN};
    if (poll(set, count, timeout_ms) <= 0)
        return 0;
    uint64_t ready = 0;
    for (size_t i = 0; i < count; i++)
        if (set[i].revents != 0)
            ready |= (uint64_t)1 << i;
    return ready;
}
