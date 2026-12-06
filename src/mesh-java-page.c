/*
 * MeshMC - Minecraft Launcher
 * Copyright (C) 2026 Mehmet Samet Duman
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License along
 * with this program; if not, write to the Free Software Foundation, Inc.,
 * 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.
 */

#include "mesh-dialogs.h"
#include "mesh-file-system.h"
#include "mesh-java-common.h"
#include "mesh-java-utils.h"
#include "mesh-settings-page.h"

typedef struct
{
  MeshJavaInstallList *runtimes;
#ifdef MESH_MINECRAFT_HTTP
  SoupSession *session;
#endif
  GtkEditable *path, *args;
  AdwSpinRow *min, *max, *permgen;
  GtkStack *stack;
  GtkListBox *installed;
  GtkWidget *test, *remove, *use;
  gchar *checker_jar, *binary_directory;
  gboolean testing;
} JavaPage;

static JavaPage *
view_for (GtkWidget *page)
{
  return g_object_get_data (G_OBJECT (page), "mesh-java-page");
}

static void
free_view (gpointer data)
{
  JavaPage *view = data;
  g_object_unref (view->runtimes);
#ifdef MESH_MINECRAFT_HTTP
  g_clear_object (&view->session);
#endif
  g_free (view->checker_jar);
  g_free (view->binary_directory);
  g_free (view);
}

static GtkWindow *
parent_window (GtkWidget *page)
{
  GtkRoot *root = gtk_widget_get_root (page);
  return GTK_IS_WINDOW (root) ? GTK_WINDOW (root) : NULL;
}

static const gchar *
entry (GtkEditable *editable)
{
  return gtk_editable_get_text (editable);
}

static gint
amount (AdwSpinRow *row)
{
  return (gint) adw_spin_row_get_value (row);
}

static gboolean
apply (GtkWidget *page, GError **error)
{
  JavaPage *view = view_for (page);
  MeshSettings *settings = page_settings (page);
  gint min = amount (view->min), max = amount (view->max);
  const gchar *args = entry (view->args);
  gboolean ok = write_setting (settings, "MinMemAlloc", g_variant_new_int32 (MIN (min, max)), error) && write_setting (settings, "MaxMemAlloc", g_variant_new_int32 (MAX (min, max)), error) && write_setting (settings, "PermGen", g_variant_new_int32 (amount (view->permgen)), error) && write_setting (settings, "JavaPath", g_variant_new_string (entry (view->path)), error) && write_setting (settings, "JvmArgs", g_variant_new_string (args), error);
  if (ok)
    mesh_java_check_jvm_args (args, parent_window (page));
  return ok;
}

static void
path_changed (GtkEditable *path, GtkWidget *page)
{
  JavaPage *view = view_for (page);
  g_autofree gchar *trimmed = g_strstrip (g_strdup (entry (path)));
  gtk_widget_set_sensitive (view->test, *trimmed && !view->testing);
}

static void
picked_version (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) source;
  g_autoptr (GtkWidget) page = data;
  g_autoptr (MeshBaseVersion) version = mesh_version_select_dialog_finish (result, NULL);
  if (MESH_IS_JAVA_INSTALL (version))
    gtk_editable_set_text (view_for (page)->path, mesh_java_install_path (MESH_JAVA_INSTALL (version)));
}

static void
detect (GtkButton *button, GtkWidget *page)
{
  (void) button;
  JavaPage *view = view_for (page);
  g_autoptr (MeshVersionProxy) proxy = mesh_java_install_list_proxy (view->runtimes);
  const MeshVersionDialogOptions options = { .title = C_ ("JavaPage|", "Select a Java version"), .expand_column = 2 };
  mesh_version_select_dialog_choose (page, MESH_VERSION_LIST (view->runtimes), proxy, &options, NULL, picked_version, g_object_ref (page));
}

static void
picked_file (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (GtkWidget) page = data;
  g_autoptr (GFile) file = gtk_file_dialog_open_finish (GTK_FILE_DIALOG (source), result, NULL);
  g_autofree gchar *path = file ? g_file_get_path (file) : NULL;
  if (path && g_file_test (path, G_FILE_TEST_IS_REGULAR) && g_file_test (path, G_FILE_TEST_IS_EXECUTABLE))
    gtk_editable_set_text (view_for (page)->path, path);
}

static void
browse (GtkButton *button, GtkWidget *page)
{
  (void) button;
  g_autoptr (GtkFileDialog) picker = gtk_file_dialog_new ();
  gtk_file_dialog_set_title (picker, C_ ("JavaPage|", "Find Java executable"));
  gtk_file_dialog_open (picker, parent_window (page), NULL, picked_file, g_object_ref (page));
}

static void
test_finished (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) source;
  g_autoptr (GtkWidget) page = data;
  g_autoptr (MeshJavaCheckResult) checked = mesh_java_test_finish (result, NULL);
  JavaPage *view = view_for (page);
  view->testing = FALSE;
  path_changed (view->path, page);
}

static void
test_runtime (GtkButton *button, GtkWidget *page)
{
  (void) button;
  JavaPage *view = view_for (page);
  if (view->testing)
    return;
  if (!view->checker_jar)
    {
      mesh_custom_message_box_show (page, _ ("Java test failure"), _ ("Java executable or checker JAR is missing"));
      return;
    }
  const MeshJavaCheckOptions options = {
    .path = entry (view->path),
    .checker_jar = view->checker_jar,
    .launcher_binary_directory = view->binary_directory,
    .args = entry (view->args),
    .minimum_memory = amount (view->min),
    .maximum_memory = amount (view->max),
    .permgen = amount (view->permgen),
  };
  view->testing = TRUE;
  path_changed (view->path, page);
  mesh_java_test_async (parent_window (page), &options, NULL, test_finished, g_object_ref (page));
}

static GtkWidget *
button (GtkBox *box, const gchar *title, GCallback callback, GtkWidget *page)
{
  GtkWidget *control = gtk_button_new_with_label (g_dpgettext2 (GETTEXT_PACKAGE, "JavaPage|", title));
  g_signal_connect_object (control, "clicked", callback, page, 0);
  gtk_box_append (box, control);
  return control;
}

static void
selected (GtkListBox *list, GtkListBoxRow *row, GtkWidget *page)
{
  (void) list;
  JavaPage *view = view_for (page);
  gtk_widget_set_sensitive (view->remove, row != NULL);
  gtk_widget_set_sensitive (view->use, row != NULL);
}

static gboolean
real_directory (const gchar *path)
{
  return g_file_test (path, G_FILE_TEST_IS_DIR) && !g_file_test (path, G_FILE_TEST_IS_SYMLINK);
}

static void
add_installation (JavaPage *view, const gchar *vendor, const gchar *version, const gchar *directory, gchar *binary)
{
  GtkWidget *row = adw_action_row_new ();
  adw_preferences_row_set_title (ADW_PREFERENCES_ROW (row), version);
  adw_preferences_row_set_use_markup (ADW_PREFERENCES_ROW (row), FALSE);
  g_autofree gchar *subtitle = g_strconcat (vendor, "\n", binary, NULL);
  adw_action_row_set_subtitle (ADW_ACTION_ROW (row), subtitle);
  g_object_set_data_full (G_OBJECT (row), "mesh-java-directory", g_strdup (directory), g_free);
  g_object_set_data_full (G_OBJECT (row), "mesh-java-path", binary, g_free);
  gtk_list_box_append (view->installed, row);
}

static void
rescan (GtkWidget *page)
{
  JavaPage *view = view_for (page);
  GtkWidget *child;
  while ((child = gtk_widget_get_first_child (GTK_WIDGET (view->installed))))
    gtk_list_box_remove (view->installed, child);
  g_autofree gchar *root = mesh_java_managed_root (page_settings (page));
  g_autoptr (GDir) vendors = real_directory (root) ? g_dir_open (root, 0, NULL) : NULL;
  if (!vendors)
    return;
  const gchar *vendor;
  while ((vendor = g_dir_read_name (vendors)))
    {
      if (*vendor == '.')
        continue;
      g_autofree gchar *vendor_dir = g_build_filename (root, vendor, NULL);
      g_autoptr (GDir) versions = real_directory (vendor_dir) ? g_dir_open (vendor_dir, 0, NULL) : NULL;
      if (!versions)
        continue;
      const gchar *version;
      while ((version = g_dir_read_name (versions)))
        {
          if (*version == '.')
            continue;
          g_autofree gchar *directory = g_build_filename (vendor_dir, version, NULL);
          gchar *binary = real_directory (directory) ? mesh_java_find_binary (directory) : NULL;
          if (binary)
            add_installation (view, vendor, version, directory, binary);
        }
    }
}

static void
refresh (GtkButton *control, GtkWidget *page)
{
  (void) control;
  rescan (page);
}

static void
use_selected (GtkButton *control, GtkWidget *page)
{
  (void) control;
  JavaPage *view = view_for (page);
  GtkListBoxRow *row = gtk_list_box_get_selected_row (view->installed);
  if (row)
    {
      gtk_editable_set_text (view->path, g_object_get_data (G_OBJECT (row), "mesh-java-path"));
      gtk_stack_set_visible_child_name (view->stack, "settings");
    }
}

typedef struct
{
  GtkWidget *page;
  gchar *directory;
} RemoveRuntime;

static void
remove_answered (GObject *source, GAsyncResult *result, gpointer data)
{
  RemoveRuntime *request = data;
  const gchar *response = adw_alert_dialog_choose_finish (ADW_ALERT_DIALOG (source), result);
  if (g_strcmp0 (response, "remove") == 0)
    {
      g_autofree gchar *root = mesh_java_managed_root (page_settings (request->page));
      g_autofree gchar *parent = g_path_get_dirname (request->directory);
      g_autofree gchar *ancestor = g_path_get_dirname (parent);
      if (g_str_equal (ancestor, root) && real_directory (root) && real_directory (parent) && real_directory (request->directory))
        {
          g_autoptr (GError) error = NULL;
          if (!mesh_fs_remove (request->directory, &error))
            mesh_custom_message_box_show (request->page, C_ ("JavaPage|", "Remove Java Installation"), error->message);
        }
      rescan (request->page);
    }
  g_free (request->directory);
  g_object_unref (request->page);
  g_free (request);
}

static void
remove_selected (GtkButton *control, GtkWidget *page)
{
  (void) control;
  GtkListBoxRow *row = gtk_list_box_get_selected_row (view_for (page)->installed);
  if (!row)
    return;
  const gchar *directory = g_object_get_data (G_OBJECT (row), "mesh-java-directory");
  const gchar *args[] = { directory, NULL };
  g_autofree gchar *question = mesh_format (C_ ("JavaPage|", "Are you sure you want to remove this Java installation?\n\n%1"), args);
  AdwAlertDialog *alert = ADW_ALERT_DIALOG (adw_alert_dialog_new (C_ ("JavaPage|", "Remove Java Installation"), question));
  adw_alert_dialog_add_responses (alert, "cancel", _ ("Cancel"), "remove", C_ ("JavaPage|", "Remove"), NULL);
  adw_alert_dialog_set_close_response (alert, "cancel");
  adw_alert_dialog_set_default_response (alert, "cancel");
  adw_alert_dialog_set_response_appearance (alert, "remove", ADW_RESPONSE_DESTRUCTIVE);
  RemoveRuntime *request = g_new0 (RemoveRuntime, 1);
  request->page = g_object_ref (page);
  request->directory = g_strdup (directory);
  adw_alert_dialog_choose (alert, page, NULL, remove_answered, request);
}

#ifdef MESH_MINECRAFT_HTTP
static void
download_finished (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) source;
  g_autoptr (GtkWidget) page = data;
  g_autofree gchar *path = mesh_java_download_dialog_finish (result, NULL);
  if (path)
    rescan (page);
}

static void
download (GtkButton *control, GtkWidget *page)
{
  (void) control;
  mesh_java_download_dialog_choose (parent_window (page), view_for (page)->session, page_settings (page), download_finished, g_object_ref (page));
}
#endif

MeshPageSpec
mesh_java_page_new (MeshSettings *settings, MeshJavaInstallList *runtimes, SoupSession *session, const gchar *checker_jar, const gchar *binary_directory, gint ram)
{
  GtkWidget *page = gtk_box_new (GTK_ORIENTATION_VERTICAL, 12);
  JavaPage *view = g_new0 (JavaPage, 1);
  page_set_settings (page, settings);
  g_object_set_data_full (G_OBJECT (page), "mesh-java-page", view, free_view);
  view->runtimes = g_object_ref (runtimes);
  view->checker_jar = g_strdup (checker_jar);
  view->binary_directory = g_strdup (binary_directory);
#ifdef MESH_MINECRAFT_HTTP
  view->session = session ? g_object_ref (session) : NULL;
#else
  (void) session;
#endif
  view->stack = GTK_STACK (gtk_stack_new ());
  GtkWidget *switcher = gtk_stack_switcher_new ();
  gtk_stack_switcher_set_stack (GTK_STACK_SWITCHER (switcher), view->stack);
  gtk_widget_set_halign (switcher, GTK_ALIGN_CENTER);
  gtk_widget_set_vexpand (GTK_WIDGET (view->stack), TRUE);
  gtk_box_append (GTK_BOX (page), switcher);
  gtk_box_append (GTK_BOX (page), GTK_WIDGET (view->stack));

  GtkWidget *config = adw_preferences_page_new ();
  gtk_stack_add_titled (view->stack, config, "settings", C_ ("JavaPage|", "Settings"));
  AdwPreferencesGroup *memory = page_group (config, C_ ("JavaPage|", "Memory"));
  gint min = setting_integer (settings, "MinMemAlloc"), max = setting_integer (settings, "MaxMemAlloc");
  gint maximum = ram > 0 ? MAX (128, ram) : 65536;
  view->min = ADW_SPIN_ROW (page_memory (memory, C_ ("JavaPage|", "Minimum memory allocation:"),
                                         C_ ("JavaPage|", "The amount of memory Minecraft is started with."), 128, maximum, 128, MIN (min, max)));
  view->max = ADW_SPIN_ROW (page_memory (memory, C_ ("JavaPage|", "Maximum memory allocation:"),
                                         C_ ("JavaPage|", "The maximum amount of memory Minecraft is allowed to use."), 128, maximum, 128, MAX (min, max)));
  view->permgen = ADW_SPIN_ROW (page_memory (memory, "PermGen:",
                                             C_ ("JavaPage|", "The amount of memory available to store loaded Java classes."), 64, 999999999, 8, setting_integer (settings, "PermGen")));
  adw_action_row_set_subtitle (ADW_ACTION_ROW (view->min), C_ ("JavaPage|", "The amount of memory Minecraft is started with."));
  adw_action_row_set_subtitle (ADW_ACTION_ROW (view->max), C_ ("JavaPage|", "The maximum amount of memory Minecraft is allowed to use."));
  adw_action_row_set_subtitle (ADW_ACTION_ROW (view->permgen), C_ ("JavaPage|", "The amount of memory available to store loaded Java classes."));
  AdwPreferencesGroup *java = page_group (config, C_ ("JavaPage|", "Java Runtime"));
  g_autofree gchar *path = setting_string (settings, "JavaPath");
  g_autofree gchar *args = setting_string (settings, "JvmArgs");
  view->path = GTK_EDITABLE (page_entry (java, C_ ("JavaPage|", "Java path:"), path, FALSE));
  GtkBox *path_actions = GTK_BOX (gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 6));
  GtkWidget *browse_button = button (path_actions, NC_ ("JavaPage|", "..."), G_CALLBACK (browse), page);
  gtk_widget_set_tooltip_text (browse_button, C_ ("JavaPage|", "Find Java executable"));
  button (path_actions, NC_ ("JavaPage|", "Auto-detect..."), G_CALLBACK (detect), page);
  adw_preferences_group_add (java, GTK_WIDGET (path_actions));
  view->args = GTK_EDITABLE (page_entry (java, C_ ("JavaPage|", "JVM arguments:"), args, FALSE));
  GtkBox *test_actions = GTK_BOX (gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 6));
  view->test = button (test_actions, NC_ ("JavaPage|", "Test"), G_CALLBACK (test_runtime), page);
  adw_preferences_group_add (java, GTK_WIDGET (test_actions));
  g_signal_connect_object (view->path, "changed", G_CALLBACK (path_changed), page, 0);
  path_changed (view->path, page);

  GtkWidget *installations = adw_preferences_page_new ();
  gtk_stack_add_titled (view->stack, installations, "installations", C_ ("JavaPage|", "Installations"));
  AdwPreferencesGroup *managed = page_group (installations, C_ ("JavaPage|", "Installed Java Runtimes"));
  view->installed = GTK_LIST_BOX (gtk_list_box_new ());
  gtk_widget_add_css_class (GTK_WIDGET (view->installed), "boxed-list");
  adw_preferences_group_add (managed, GTK_WIDGET (view->installed));
  GtkBox *actions = GTK_BOX (gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 6));
#ifdef MESH_MINECRAFT_HTTP
  GtkWidget *download_button = button (actions, NC_ ("JavaPage|", "Download Java..."), G_CALLBACK (download), page);
  gtk_widget_set_sensitive (download_button, view->session != NULL);
#endif
  button (actions, NC_ ("JavaPage|", "Refresh"), G_CALLBACK (refresh), page);
  view->remove = button (actions, NC_ ("JavaPage|", "Remove"), G_CALLBACK (remove_selected), page);
  view->use = button (actions, NC_ ("JavaPage|", "Use Selected"), G_CALLBACK (use_selected), page);
  adw_preferences_group_add (managed, GTK_WIDGET (actions));
  g_signal_connect_object (view->installed, "row-selected", G_CALLBACK (selected), page, 0);
  selected (view->installed, NULL, page);
  rescan (page);
  return (MeshPageSpec){ .id = "java-settings", .title = C_ ("JavaPage|", "Java"), .help = "Java-settings", .apply = apply, .content = page };
}
