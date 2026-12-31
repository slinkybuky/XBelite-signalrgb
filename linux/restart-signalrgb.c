#include "restart-signalrgb.h"

#include <gio/gdesktopappinfo.h>
#include <glib/gstdio.h>
#include <string.h>
#include <unistd.h>

#define WATCHER "org.kde.StatusNotifierWatcher"
#define PROPERTIES "org.freedesktop.DBus.Properties"
#define MENU "com.canonical.dbusmenu"

static gboolean running_signalrgb(gint pid)
{
    g_autofree char *path = g_strdup_printf("/proc/%d/stat", pid);
    GStatBuf info;
    if (g_stat(path, &info) || info.st_uid != getuid())
        return FALSE;
    g_autofree char *stat = NULL;
    if (!g_file_get_contents(path, &stat, NULL, NULL))
        return FALSE;
    const char *name = strchr(stat, '(');
    const char *end = strrchr(stat, ')');
    return name && end && end - name == sizeof("SignalRgb") &&
           g_ascii_strncasecmp(name + 1, "SignalRgb", sizeof("SignalRgb") - 1) == 0 &&
           end[1] == ' ' && end[2] != 'Z' && end[2] != 'X';
}

static gint find_signalrgb(void)
{
    g_autoptr(GDir) processes = g_dir_open("/proc", 0, NULL);
    if (!processes)
        return 0;
    const char *entry;
    while ((entry = g_dir_read_name(processes))) {
        char *end;
        gint64 pid = g_ascii_strtoll(entry, &end, 10);
        if (!*end && pid > 0 && pid <= G_MAXINT && running_signalrgb((gint)pid))
            return (gint)pid;
    }
    return 0;
}

static GVariant *get_property(GDBusConnection *bus, const char *name, const char *path,
                              const char *interface, const char *property)
{
    g_autoptr(GVariant) reply = g_dbus_connection_call_sync(bus, name, path, PROPERTIES,
        "Get", g_variant_new("(ss)", interface, property), G_VARIANT_TYPE("(v)"),
        G_DBUS_CALL_FLAGS_NONE, 700, NULL, NULL);
    GVariant *value = NULL;
    if (reply)
        g_variant_get(reply, "(v)", &value);
    return value;
}

static gint find_quit_item(GVariant *node)
{
    gint id;
    g_autoptr(GVariant) properties = NULL;
    g_autoptr(GVariant) children = NULL;
    g_variant_get(node, "(i@a{sv}@av)", &id, &properties, &children);
    const char *label;
    if (g_variant_lookup(properties, "label", "&s", &label)) {
        g_autofree char *plain = g_strdup(label);
        g_strdelimit(plain, "_&", ' ');
        g_strstrip(plain);
        if (g_ascii_strcasecmp(plain, "Quit") == 0 ||
            g_ascii_strcasecmp(plain, "Exit") == 0 ||
            g_ascii_strcasecmp(plain, "Quit SignalRGB") == 0)
            return id;
    }

    GVariantIter iterator;
    g_variant_iter_init(&iterator, children);
    GVariant *child;
    while (g_variant_iter_next(&iterator, "v", &child)) {
        g_autoptr(GVariant) item = child;
        id = find_quit_item(item);
        if (id >= 0)
            return id;
    }
    return -1;
}

static gboolean request_quit(gint pid)
{
    g_autoptr(GDBusConnection) bus = g_bus_get_sync(G_BUS_TYPE_SESSION, NULL, NULL);
    if (!bus)
        return FALSE;
    g_autoptr(GVariant) items = get_property(bus, WATCHER, "/StatusNotifierWatcher",
        WATCHER, "RegisteredStatusNotifierItems");
    if (!items || !g_variant_is_of_type(items, G_VARIANT_TYPE_STRING_ARRAY))
        return FALSE;

    GVariantIter iterator;
    const char *item;
    g_variant_iter_init(&iterator, items);
    while (g_variant_iter_next(&iterator, "&s", &item)) {
        const char *path = strchr(item, '/');
        g_autofree char *name = path ? g_strndup(item, (gsize)(path - item)) : g_strdup(item);
        g_autoptr(GVariant) owner = g_dbus_connection_call_sync(bus, "org.freedesktop.DBus",
            "/org/freedesktop/DBus", "org.freedesktop.DBus", "GetConnectionUnixProcessID",
            g_variant_new("(s)", name), G_VARIANT_TYPE("(u)"), G_DBUS_CALL_FLAGS_NONE, 500, NULL, NULL);
        guint process_id;
        if (!owner)
            continue;
        g_variant_get(owner, "(u)", &process_id);
        if (process_id != (guint)pid || !running_signalrgb(pid))
            continue;

        g_autoptr(GVariant) menu = get_property(bus, name, path ? path : "/StatusNotifierItem",
            "org.kde.StatusNotifierItem", "Menu");
        if (!menu || !g_variant_is_of_type(menu, G_VARIANT_TYPE_OBJECT_PATH))
            continue;
        const char *menu_path = g_variant_get_string(menu, NULL);
        const char *fields[] = {"label", NULL};
        g_autoptr(GVariant) layout = g_dbus_connection_call_sync(bus, name, menu_path,
            MENU, "GetLayout", g_variant_new("(ii^as)", 0, -1, fields),
            G_VARIANT_TYPE("(u(ia{sv}av))"), G_DBUS_CALL_FLAGS_NONE, 700, NULL, NULL);
        if (!layout)
            continue;
        g_autoptr(GVariant) node = g_variant_get_child_value(layout, 1);
        gint quit = find_quit_item(node);
        if (quit < 0)
            continue;
        g_autoptr(GVariant) reply = g_dbus_connection_call_sync(bus, name, menu_path,
            MENU, "Event", g_variant_new("(isvu)", quit, "clicked", g_variant_new_int32(0), 0u),
            G_VARIANT_TYPE_UNIT, G_DBUS_CALL_FLAGS_NONE, 700, NULL, NULL);
        return reply != NULL;
    }
    return FALSE;
}

struct wait_state {
    GtkWidget *dialog;
    gint pid;
    gint64 deadline;
};

static gboolean check_exit(gpointer data)
{
    struct wait_state *state = data;
    if (!running_signalrgb(state->pid))
        gtk_dialog_response(GTK_DIALOG(state->dialog), GTK_RESPONSE_ACCEPT);
    else if (g_get_monotonic_time() >= state->deadline)
        gtk_dialog_response(GTK_DIALOG(state->dialog), GTK_RESPONSE_REJECT);
    return G_SOURCE_CONTINUE;
}

gboolean restart_signalrgb(GError **error)
{
    gint pid = find_signalrgb();
    if (pid) {
        gboolean requested = request_quit(pid);
        GtkWidget *dialog = gtk_message_dialog_new(NULL, GTK_DIALOG_MODAL, GTK_MESSAGE_INFO,
            GTK_BUTTONS_CANCEL, "Waiting for SignalRGB to close");
        gtk_window_set_title(GTK_WINDOW(dialog), "XBelite SignalRGB");
        gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(dialog), "%s", requested ?
            "Setup will reopen SignalRGB once it exits." :
            "Choose Quit from the SignalRGB system tray icon. Setup will reopen it once it exits.");
        struct wait_state state = {dialog, pid, g_get_monotonic_time() + 30 * G_TIME_SPAN_SECOND};
        guint timer = g_timeout_add(200, check_exit, &state);
        gint response = gtk_dialog_run(GTK_DIALOG(dialog));
        g_source_remove(timer);
        gtk_widget_destroy(dialog);
        if (response == GTK_RESPONSE_REJECT) {
            g_set_error_literal(error, G_IO_ERROR, G_IO_ERROR_TIMED_OUT,
                "SignalRGB is still running. Use Quit from its system tray icon and then open it again.");
            return FALSE;
        }
        if (response != GTK_RESPONSE_ACCEPT)
            return TRUE;
    }

    if (find_signalrgb())
        return TRUE;
    g_autoptr(GDesktopAppInfo) desktop = g_desktop_app_info_new("signalrgb.desktop");
    if (desktop)
        return g_app_info_launch(G_APP_INFO(desktop), NULL, NULL, error);
    char *args[] = {"signalrgb", NULL};
    return g_spawn_async(NULL, args, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, error);
}
