#include <gtk/gtk.h>
#include <glib/gstdio.h>
#include <unistd.h>

#include "installer-payload.h"
#include "restart-signalrgb.h"

#define TITLE "XBelite SignalRGB"
#define MENU_FILE "xbelite-signalrgb-uninstall.desktop"

struct operation {
    GMainLoop *loop;
    char *output;
    char *diagnostic;
    GError *error;
    gboolean success;
};

static void show_message(GtkMessageType type, const char *message, const char *detail)
{
    GtkWidget *dialog = gtk_message_dialog_new(NULL, GTK_DIALOG_MODAL, type,
                                                GTK_BUTTONS_CLOSE, "%s", message);
    gtk_window_set_title(GTK_WINDOW(dialog), TITLE);
    if (detail && *detail)
        gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(dialog), "%s", detail);
    gtk_dialog_run(GTK_DIALOG(dialog));
    gtk_widget_destroy(dialog);
}

static void show_completion(gboolean uninstall)
{
    GtkWidget *dialog = gtk_message_dialog_new(NULL, GTK_DIALOG_MODAL, GTK_MESSAGE_INFO,
        GTK_BUTTONS_NONE, "%s", uninstall ? "Uninstallation complete" : "Installation complete");
    gtk_window_set_title(GTK_WINDOW(dialog), TITLE);
    gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(dialog), "%s", uninstall ?
        "Restart SignalRGB to unload the plugin." :
        "Restart SignalRGB to load the plugin. Use Uninstall XBelite SignalRGB in the application menu to remove it.");
    gtk_dialog_add_buttons(GTK_DIALOG(dialog), "_Close", GTK_RESPONSE_CLOSE,
                           "_Restart SignalRGB", GTK_RESPONSE_ACCEPT, NULL);
    gtk_dialog_set_default_response(GTK_DIALOG(dialog), GTK_RESPONSE_CLOSE);
    gint response = gtk_dialog_run(GTK_DIALOG(dialog));
    gtk_widget_destroy(dialog);

    g_autoptr(GError) error = NULL;
    if (response == GTK_RESPONSE_ACCEPT && !restart_signalrgb(&error))
        show_message(GTK_MESSAGE_WARNING, "Could not restart SignalRGB", error->message);
}

static void finished(GObject *object, GAsyncResult *result, gpointer data)
{
    struct operation *operation = data;
    GSubprocess *process = G_SUBPROCESS(object);
    if (g_subprocess_communicate_utf8_finish(process, result, &operation->output,
                                            &operation->diagnostic, &operation->error))
        operation->success = g_subprocess_get_successful(process);
    g_main_loop_quit(operation->loop);
}

static gboolean run_installer(const char *const *args, gboolean uninstall)
{
    g_autoptr(GError) error = NULL;
    g_autoptr(GSubprocess) process = g_subprocess_newv(args, G_SUBPROCESS_FLAGS_STDOUT_PIPE |
        G_SUBPROCESS_FLAGS_STDERR_PIPE, &error);
    if (!process) {
        show_message(GTK_MESSAGE_ERROR, "Could not start setup", error->message);
        return FALSE;
    }

    GtkWidget *progress = gtk_message_dialog_new(NULL, GTK_DIALOG_MODAL, GTK_MESSAGE_INFO,
        GTK_BUTTONS_NONE, "%s", uninstall ? "Removing Xbox lighting…" : "Installing Xbox lighting…");
    gtk_window_set_title(GTK_WINDOW(progress), TITLE);
    gtk_window_set_deletable(GTK_WINDOW(progress), FALSE);
    gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(progress),
        "The system may ask you to authorize the driver changes.");
    GtkWidget *spinner = gtk_spinner_new();
    gtk_box_pack_start(GTK_BOX(gtk_dialog_get_content_area(GTK_DIALOG(progress))),
                       spinner, FALSE, FALSE, 8);
    gtk_spinner_start(GTK_SPINNER(spinner));
    gtk_widget_show_all(progress);

    struct operation operation = {.loop = g_main_loop_new(NULL, FALSE)};
    g_subprocess_communicate_utf8_async(process, NULL, NULL, finished, &operation);
    g_main_loop_run(operation.loop);
    g_main_loop_unref(operation.loop);
    gtk_widget_destroy(progress);

    if (!operation.success) {
        const char *diagnostic = operation.error ? operation.error->message :
            (operation.diagnostic && *operation.diagnostic ? operation.diagnostic : operation.output);
        if (diagnostic && g_utf8_strlen(diagnostic, -1) > 1600)
            diagnostic = g_utf8_offset_to_pointer(diagnostic, g_utf8_strlen(diagnostic, -1) - 1600);
        show_message(GTK_MESSAGE_ERROR, "Setup did not complete", diagnostic);
    }

    g_clear_error(&operation.error);
    g_free(operation.output);
    g_free(operation.diagnostic);
    return operation.success;
}

static const char *choose_driver(void)
{
    GtkWidget *dialog = gtk_message_dialog_new(NULL, GTK_DIALOG_MODAL, GTK_MESSAGE_QUESTION,
                                               GTK_BUTTONS_NONE, "Install Xbox Elite lighting?");
    gtk_window_set_title(GTK_WINDOW(dialog), TITLE);
    gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(dialog),
        "Select the gamepad driver to use. Setup will install the SignalRGB plugin and add an uninstall entry to the application menu.");
    gtk_dialog_add_buttons(GTK_DIALOG(dialog), "_Cancel", GTK_RESPONSE_CANCEL,
                           "_Install", GTK_RESPONSE_OK, NULL);
    gtk_dialog_set_default_response(GTK_DIALOG(dialog), GTK_RESPONSE_OK);

    GtkWidget *drivers = gtk_combo_box_text_new();
    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(drivers), "xpad", "xpad (standard wired Xbox driver)");
    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(drivers), "xbelite2", "xbelite2 (requires existing driver)");
    gboolean using_xbelite2 = g_file_test("/sys/module/xbelite2", G_FILE_TEST_IS_DIR) ||
        g_file_test("/sys/module/xbelite_signalrgb_xbelite2", G_FILE_TEST_IS_DIR);
    gtk_combo_box_set_active_id(GTK_COMBO_BOX(drivers), using_xbelite2 ? "xbelite2" : "xpad");
    gtk_box_pack_start(GTK_BOX(gtk_dialog_get_content_area(GTK_DIALOG(dialog))), drivers, FALSE, FALSE, 10);
    gtk_widget_show_all(dialog);

    const char *driver = NULL;
    if (gtk_dialog_run(GTK_DIALOG(dialog)) == GTK_RESPONSE_OK) {
        const char *selected = gtk_combo_box_get_active_id(GTK_COMBO_BOX(drivers));
        driver = g_strcmp0(selected, "xbelite2") == 0 ? "xbelite2" : "xpad";
    }
    gtk_widget_destroy(dialog);
    return driver;
}

static gboolean confirm_uninstall(void)
{
    GtkWidget *dialog = gtk_message_dialog_new(NULL, GTK_DIALOG_MODAL, GTK_MESSAGE_QUESTION,
        GTK_BUTTONS_NONE, "Uninstall Xbox Elite lighting?");
    gtk_window_set_title(GTK_WINDOW(dialog), TITLE);
    gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(dialog),
        "Setup will remove the plugin and restore the original gamepad driver.");
    gtk_dialog_add_buttons(GTK_DIALOG(dialog), "_Cancel", GTK_RESPONSE_CANCEL,
                           "_Uninstall", GTK_RESPONSE_OK, NULL);
    gboolean confirmed = gtk_dialog_run(GTK_DIALOG(dialog)) == GTK_RESPONSE_OK;
    gtk_widget_destroy(dialog);
    return confirmed;
}

static gboolean register_uninstaller(GError **error)
{
    g_autofree char *state = g_build_filename(g_get_home_dir(), ".local", "share", "xbelite-signalrgb", NULL);
    g_autofree char *binary = g_build_filename(state, "xbelite-installer", NULL);
    g_autofree char *applications = g_build_filename(g_get_user_data_dir(), "applications", NULL);
    g_autofree char *launcher = g_build_filename(applications, MENU_FILE, NULL);

    if (g_mkdir_with_parents(state, 0755) || g_mkdir_with_parents(applications, 0755)) {
        g_set_error_literal(error, G_FILE_ERROR, G_FILE_ERROR_FAILED,
                            "Could not create the application menu directory.");
        return FALSE;
    }

    g_autofree char *executable = g_file_read_link("/proc/self/exe", error);
    if (!executable)
        return FALSE;

    if (g_strcmp0(executable, binary) != 0) {
        g_autoptr(GFile) source = g_file_new_for_path(executable);
        g_autoptr(GFile) target = g_file_new_for_path(binary);
        /* Replace through a separate file so a running copy can finish cleanly. */
        g_autofree char *temporary = g_build_filename(state, ".xbelite-installer-new", NULL);
        g_autoptr(GFile) pending = g_file_new_for_path(temporary);
        if (!g_file_copy(source, pending, G_FILE_COPY_OVERWRITE, NULL, NULL, NULL, error) ||
            !g_file_move(pending, target, G_FILE_COPY_OVERWRITE, NULL, NULL, NULL, error)) {
            g_unlink(temporary);
            return FALSE;
        }
    }

    if (g_chmod(binary, 0755)) {
        g_set_error_literal(error, G_FILE_ERROR, G_FILE_ERROR_FAILED,
                            "Could not make the uninstaller executable.");
        return FALSE;
    }

    g_autoptr(GString) exec = g_string_new("\"");
    for (const char *c = binary; *c; c++) {
        if (strchr("\"\\`$", *c))
            g_string_append_c(exec, '\\');
        if (*c == '%')
            g_string_append_c(exec, '%');
        g_string_append_c(exec, *c);
    }
    g_string_append(exec, "\" --uninstall");

    g_autoptr(GKeyFile) desktop = g_key_file_new();
    g_key_file_set_string(desktop, "Desktop Entry", "Type", "Application");
    g_key_file_set_string(desktop, "Desktop Entry", "Name", "Uninstall XBelite SignalRGB");
    g_key_file_set_string(desktop, "Desktop Entry", "Exec", exec->str);
    g_key_file_set_boolean(desktop, "Desktop Entry", "Terminal", FALSE);
    g_key_file_set_string(desktop, "Desktop Entry", "Categories", "Utility;");
    return g_key_file_save_to_file(desktop, launcher, error);
}

int main(int argc, char **argv)
{
    const gboolean uninstall = argc == 2 && g_strcmp0(argv[1], "--uninstall") == 0;
    if (argc > 1 && !uninstall) {
        g_print("Usage: %s [--uninstall]\n", argv[0]);
        return g_strcmp0(argv[1], "--help") == 0 ? 0 : 2;
    }
    if (!gtk_init_check(NULL, NULL)) {
        g_printerr("Open the installer from a desktop session with GTK 3.\n");
        return 1;
    }
    if (!getuid()) {
        show_message(GTK_MESSAGE_ERROR, "Open setup as your regular user",
                     "Setup will ask for administrator approval for the driver.");
        return 1;
    }

    const char *driver = uninstall ? NULL : choose_driver();
    if ((uninstall && !confirm_uninstall()) || (!uninstall && !driver))
        return 0;

    g_autoptr(GError) error = NULL;
    g_autofree char *work = g_dir_make_tmp("xbelite-installer-XXXXXX", &error);
    if (!work) {
        show_message(GTK_MESSAGE_ERROR, "Could not prepare setup", error->message);
        return 1;
    }
    g_autofree char *archive = g_build_filename(work, "payload.tar.gz", NULL);
    g_autofree char *script = g_build_filename(work, uninstall ? "uninstall-linux.sh" : "install-linux.sh", NULL);
    g_autofree char *option = driver ? g_strdup_printf("--%s-source", driver) : NULL;
    g_autofree char *filename = driver ? g_strdup_printf("%s.c", driver) : NULL;
    g_autofree char *source = filename ? g_build_filename(work, "sources", filename, NULL) : NULL;
    char *unpack[] = {"tar", "-xzf", archive, "-C", work, NULL};
    gint status = 0;
    gboolean success = FALSE;
    if (g_file_set_contents(archive, (const char *)installer_payload, installer_payload_len, &error) &&
        g_spawn_sync(NULL, unpack, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL,
                     NULL, NULL, &status, &error) &&
        g_spawn_check_wait_status(status, &error)) {
        const char *args[] = {"bash", script, option, source, NULL};
        g_setenv("XBELITE_GUI", "1", TRUE);
        success = run_installer(args, uninstall);
    } else {
        show_message(GTK_MESSAGE_ERROR, "Could not unpack setup", error->message);
    }

    char *cleanup[] = {"rm", "-rf", "--", work, NULL};
    g_spawn_sync(NULL, cleanup, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, NULL, NULL, NULL);
    if (success && !uninstall && !register_uninstaller(&error)) {
        g_autofree char *detail = g_strdup_printf("%s\n\nRestart SignalRGB to load the plugin. "
            "Use this installer with --uninstall if you need to remove it.", error->message);
        show_message(GTK_MESSAGE_WARNING, "Installed, but the uninstall entry could not be added", detail);
        return 1;
    }
    if (success)
        show_completion(uninstall);
    return success ? 0 : 1;
}
