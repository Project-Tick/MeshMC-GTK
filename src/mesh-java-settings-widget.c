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

#include <adwaita.h>

#include "mesh-config.h"
#include "mesh-file-system.h"
#include "mesh-java-common.h"
#include "mesh-widgets.h"

typedef struct
{
  GtkWidget *versions;
  GtkEditable *path;
  GtkButton *status_button;
  GtkSpinButton *min;
  GtkSpinButton *max;
  GtkSpinButton *permgen;
  GtkWidget *permgen_row;
  gchar *jar;
  gchar *directory;
  MeshJavaCheckResult *result;
  GCancellable *probe;
  MeshJavaWidgetStatus status;
  gboolean updating;
} JavaWidgets;

typedef struct
{
  GWeakRef widget;
  GCancellable *cancellable;
} JavaProbe;

static void check_path (GtkWidget *widget, gboolean explicit_request);

static JavaWidgets *
java_widgets (GtkWidget *widget)
{
  return g_object_get_data (G_OBJECT (widget), "mesh-java-settings");
}

static void
free_java_widgets (gpointer data)
{
  JavaWidgets *view = data;
  if (view->probe)
    g_cancellable_cancel (view->probe);
  g_clear_object (&view->probe);
  g_clear_pointer (&view->result, mesh_java_check_result_free);
  g_free (view->jar);
  g_free (view->directory);
  g_free (view);
}

static void
set_status (JavaWidgets *view, MeshJavaWidgetStatus status)
{
  view->status = status;
  const gchar *icon = status == MESH_JAVA_WIDGET_VALID                                         ? "object-select-symbolic"
                      : status == MESH_JAVA_WIDGET_PENDING || status == MESH_JAVA_WIDGET_UNSET ? "dialog-question-symbolic"
                                                                                               : "dialog-error-symbolic";
  gtk_button_set_icon_name (view->status_button, icon);
}

static void
probe_done (GObject *source, GAsyncResult *res, gpointer data)
{
  (void) source;
  JavaProbe *probe = data;
  g_autoptr (GtkWidget) widget = g_weak_ref_get (&probe->widget);
  g_autoptr (GCancellable) cancellable = probe->cancellable;
  g_weak_ref_clear (&probe->widget);
  g_free (probe);
  g_autoptr (GError) error = NULL;
  g_autoptr (MeshJavaCheckResult) result = mesh_java_check_finish (res, &error);
  if (!widget)
    return;
  JavaWidgets *view = java_widgets (widget);
  if (view->probe != cancellable)
    return;
  g_clear_object (&view->probe);
  view->result = g_steal_pointer (&result);
  set_status (view, view->result && view->result->validity == MESH_JAVA_CHECK_VALID
                        ? MESH_JAVA_WIDGET_VALID
                        : MESH_JAVA_WIDGET_INVALID);
}

static void
check_path (GtkWidget *widget, gboolean explicit_request)
{
  JavaWidgets *view = java_widgets (widget);
  if (view->probe)
    g_cancellable_cancel (view->probe);
  g_clear_object (&view->probe);
  g_clear_pointer (&view->result, mesh_java_check_result_free);
  const gchar *path = gtk_editable_get_text (view->path);
  g_autofree gchar *trimmed = g_strstrip (g_strdup (path));
  gtk_widget_set_sensitive (GTK_WIDGET (view->status_button), *trimmed != '\0');
  g_autofree gchar *resolved = *trimmed ? mesh_fs_resolve_executable (trimmed) : NULL;
  g_autofree gchar *name = resolved ? g_path_get_basename (resolved) : NULL;
  g_autofree gchar *lower = name ? g_ascii_strdown (name, -1) : NULL;
  if (!explicit_request && (!lower || !strstr (lower, "java")))
    {
      set_status (view, MESH_JAVA_WIDGET_UNSET);
      return;
    }
  if (!resolved)
    {
      set_status (view, MESH_JAVA_WIDGET_NOT_FOUND);
      return;
    }
  set_status (view, MESH_JAVA_WIDGET_PENDING);
  view->probe = g_cancellable_new ();
  JavaProbe *probe = g_new0 (JavaProbe, 1);
  g_weak_ref_init (&probe->widget, widget);
  probe->cancellable = g_object_ref (view->probe);
  const MeshJavaCheckOptions options = {
    .path = resolved,
    .checker_jar = view->jar,
    .launcher_binary_directory = view->directory,
    .minimum_memory = gtk_spin_button_get_value_as_int (view->min),
    .maximum_memory = gtk_spin_button_get_value_as_int (view->max),
    .permgen = gtk_widget_get_visible (view->permgen_row) ? gtk_spin_button_get_value_as_int (view->permgen) : 0,
  };
  mesh_java_check_async (&options, view->probe, probe_done, probe);
}

static void
set_path (GtkWidget *widget, const gchar *path)
{
  JavaWidgets *view = java_widgets (widget);
  view->updating = TRUE;
  gtk_editable_set_text (view->path, path ? path : "");
  view->updating = FALSE;
  check_path (widget, TRUE);
}

static void
path_edited (GtkEditable *entry, GtkWidget *widget)
{
  (void) entry;
  if (!java_widgets (widget)->updating)
    check_path (widget, FALSE);
}

static void
version_selected (GtkSingleSelection *selection, GParamSpec *property, GtkWidget *widget)
{
  (void) property;
  MeshJavaInstall *install = gtk_single_selection_get_selected_item (selection);
  if (!install || !MESH_IS_JAVA_INSTALL (install))
    return;
  JavaWidgets *view = java_widgets (widget);
  gtk_widget_set_visible (view->permgen_row, mesh_java_version_requires_permgen (mesh_java_install_version (install)));
  set_path (widget, mesh_java_install_path (install));
}

static void
memory_changed (GtkSpinButton *spin, GtkWidget *widget)
{
  JavaWidgets *view = java_widgets (widget);
  if (view->updating)
    return;
  view->updating = TRUE;
  gint min = gtk_spin_button_get_value_as_int (view->min);
  gint max = gtk_spin_button_get_value_as_int (view->max);
  if (min > max)
    gtk_spin_button_set_value (spin == view->min ? view->max : view->min, spin == view->min ? min : max);
  view->updating = FALSE;
  check_path (widget, FALSE);
}

static GtkWindow *
root_window (GtkWidget *widget)
{
  GtkRoot *root = gtk_widget_get_root (widget);
  return GTK_IS_WINDOW (root) ? GTK_WINDOW (root) : NULL;
}

static void
file_chosen (GObject *source, GAsyncResult *result, gpointer data)
{
  GWeakRef *weak = data;
  g_autoptr (GtkWidget) widget = g_weak_ref_get (weak);
  g_weak_ref_clear (weak);
  g_free (weak);
  g_autoptr (GFile) file = gtk_file_dialog_open_finish (GTK_FILE_DIALOG (source), result, NULL);
  if (file && widget)
    {
      g_autofree gchar *path = g_file_get_path (file);
      if (path)
        set_path (widget, path);
    }
}

static void
browse (GtkButton *button, GtkWidget *widget)
{
  (void) button;
  g_autoptr (GtkFileDialog) dialog = gtk_file_dialog_new ();
  gtk_file_dialog_set_title (dialog, C_ ("JavaSettingsWidget|", "Find Java executable"));
  g_autoptr (GListStore) filters = g_list_store_new (GTK_TYPE_FILE_FILTER);
  g_autoptr (GtkFileFilter) filter = gtk_file_filter_new ();
  gtk_file_filter_set_name (filter, "Java");
#ifdef G_OS_WIN32
  gtk_file_filter_add_pattern (filter, "javaw.exe");
#else
  gtk_file_filter_add_pattern (filter, "java");
#endif
  g_list_store_append (filters, filter);
  gtk_file_dialog_set_filters (dialog, G_LIST_MODEL (filters));
  GWeakRef *weak = g_new0 (GWeakRef, 1);
  g_weak_ref_init (weak, widget);
  gtk_file_dialog_open (dialog, root_window (widget), NULL, file_chosen, weak);
}

static void
show_status (GtkButton *button, GtkWidget *widget)
{
  (void) button;
  JavaWidgets *view = java_widgets (widget);
  if (view->status == MESH_JAVA_WIDGET_UNSET)
    check_path (widget, TRUE);
  if (view->status == MESH_JAVA_WIDGET_PENDING)
    return;
  if (view->result)
    mesh_java_show_check_result (root_window (widget), view->result, TRUE);
  else if (root_window (widget))
    {
      AdwAlertDialog *dialog = ADW_ALERT_DIALOG (adw_alert_dialog_new (_ ("Java test failure"),
                                                                       _ ("The specified file either doesn't exist or is not a proper executable.")));
      adw_alert_dialog_add_response (dialog, "close", _ ("Close"));
      adw_alert_dialog_set_close_response (dialog, "close");
      adw_dialog_present (ADW_DIALOG (dialog), widget);
    }
}

static GtkSpinButton *
add_memory (AdwPreferencesGroup *group, const gchar *title, const gchar *tooltip, gint lower, gint upper, gint step, gint initial, GtkWidget **row_out)
{
  AdwActionRow *row = ADW_ACTION_ROW (adw_action_row_new ());
  adw_preferences_row_set_title (ADW_PREFERENCES_ROW (row), title);
  GtkWidget *spin = gtk_spin_button_new_with_range (lower, upper, step);
  gtk_spin_button_set_value (GTK_SPIN_BUTTON (spin), initial);
  gtk_widget_set_valign (spin, GTK_ALIGN_CENTER);
  gtk_widget_set_tooltip_text (spin, tooltip);
  gtk_accessible_update_property (GTK_ACCESSIBLE (spin), GTK_ACCESSIBLE_PROPERTY_LABEL, title, -1);
  adw_action_row_add_suffix (row, spin);
  adw_action_row_add_suffix (row, gtk_label_new ("MiB"));
  adw_action_row_set_activatable_widget (row, spin);
  adw_preferences_group_add (group, GTK_WIDGET (row));
  if (row_out)
    *row_out = GTK_WIDGET (row);
  return GTK_SPIN_BUTTON (spin);
}

GtkWidget *
mesh_java_settings_widget_new (MeshJavaInstallList *list, const gchar *jar, const gchar *directory, gint available_memory, gint min, gint max, gint permgen)
{
  GtkWidget *widget = gtk_box_new (GTK_ORIENTATION_VERTICAL, 12);
  JavaWidgets *view = g_new0 (JavaWidgets, 1);
  view->jar = g_strdup (jar);
  view->directory = g_strdup (directory);
  g_object_set_data_full (G_OBJECT (widget), "mesh-java-settings", view, free_java_widgets);
  g_autoptr (MeshVersionProxy) proxy = mesh_java_install_list_proxy (list);
  view->versions = mesh_version_select_widget_new (proxy);
  mesh_version_select_widget_expand_column (view->versions, 2);
  gtk_box_append (GTK_BOX (widget), view->versions);

  view->path = GTK_EDITABLE (gtk_entry_new ());
  gtk_widget_set_hexpand (GTK_WIDGET (view->path), TRUE);
  gtk_accessible_update_property (GTK_ACCESSIBLE (view->path), GTK_ACCESSIBLE_PROPERTY_LABEL, C_ ("JavaSettingsWidget|", "Find Java executable"), -1);
  gtk_box_append (GTK_BOX (widget), GTK_WIDGET (view->path));
  GtkWidget *actions = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 12);
  GtkWidget *browse_button = gtk_button_new_with_label (C_ ("JavaSettingsWidget|", "Browse"));
  gtk_box_append (GTK_BOX (actions), browse_button);
  view->status_button = GTK_BUTTON (gtk_button_new ());
  gtk_widget_set_tooltip_text (GTK_WIDGET (view->status_button), _ ("Test"));
  gtk_accessible_update_property (GTK_ACCESSIBLE (view->status_button), GTK_ACCESSIBLE_PROPERTY_LABEL, _ ("Test"), -1);
  gtk_widget_set_sensitive (GTK_WIDGET (view->status_button), FALSE);
  gtk_box_append (GTK_BOX (actions), GTK_WIDGET (view->status_button));
  gtk_box_append (GTK_BOX (widget), actions);

  AdwPreferencesGroup *memory = ADW_PREFERENCES_GROUP (adw_preferences_group_new ());
  adw_preferences_group_set_title (memory, C_ ("JavaSettingsWidget|", "Memory"));
  gint upper = available_memory > 0 ? MAX (available_memory, 128) : G_MAXINT;
  view->min = add_memory (memory, C_ ("JavaSettingsWidget|", "Minimum memory allocation:"), C_ ("JavaSettingsWidget|", "The amount of memory Minecraft is started with."), 128, upper, 128, min, NULL);
  view->max = add_memory (memory, C_ ("JavaSettingsWidget|", "Maximum memory allocation:"), C_ ("JavaSettingsWidget|", "The maximum amount of memory Minecraft is allowed to use."), 128, upper, 128, MAX (min, max), NULL);
  view->permgen = add_memory (memory, "PermGen:", C_ ("JavaSettingsWidget|", "The amount of memory available to store loaded Java classes."), 64, upper, 8, permgen, &view->permgen_row);
  gtk_widget_set_visible (view->permgen_row, FALSE);
  gtk_box_append (GTK_BOX (widget), GTK_WIDGET (memory));

  set_status (view, MESH_JAVA_WIDGET_UNSET);
  g_signal_connect_object (view->path, "changed", G_CALLBACK (path_edited), widget, 0);
  g_signal_connect_object (browse_button, "clicked", G_CALLBACK (browse), widget, 0);
  g_signal_connect_object (view->status_button, "clicked", G_CALLBACK (show_status), widget, 0);
  g_signal_connect_object (view->min, "value-changed", G_CALLBACK (memory_changed), widget, 0);
  g_signal_connect_object (view->max, "value-changed", G_CALLBACK (memory_changed), widget, 0);
  g_signal_connect_object (view->permgen, "value-changed", G_CALLBACK (memory_changed), widget, 0);
  GtkSingleSelection *selection = mesh_version_select_widget_selection (view->versions);
  g_signal_connect_object (selection, "notify::selected-item", G_CALLBACK (version_selected), widget, 0);
  mesh_version_select_widget_initialize (view->versions, MESH_VERSION_LIST (list));
  return widget;
}

void
mesh_java_settings_widget_refresh (GtkWidget *widget)
{
  mesh_version_select_widget_reload (java_widgets (widget)->versions);
}

MeshJavaWidgetStatus
mesh_java_settings_widget_status (GtkWidget *widget)
{
  return java_widgets (widget)->status;
}

const gchar *
mesh_java_settings_widget_path (GtkWidget *widget)
{
  return gtk_editable_get_text (java_widgets (widget)->path);
}

void
mesh_java_settings_widget_memory (GtkWidget *widget, gint *min, gint *max, gint *permgen)
{
  JavaWidgets *view = java_widgets (widget);
  if (min)
    *min = gtk_spin_button_get_value_as_int (view->min);
  if (max)
    *max = gtk_spin_button_get_value_as_int (view->max);
  if (permgen)
    *permgen = gtk_widget_get_visible (view->permgen_row) ? gtk_spin_button_get_value_as_int (view->permgen) : 0;
}

static void
validation_answered (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (GTask) task = data;
  const gchar *response = adw_alert_dialog_choose_finish (ADW_ALERT_DIALOG (source), result);
  if (!g_task_return_error_if_cancelled (task))
    g_task_return_int (task, g_strcmp0 (response, "yes") == 0 ? MESH_JAVA_VALIDATE_WITHOUT_JAVA : MESH_JAVA_VALIDATE_BLOCKED);
}

void
mesh_java_settings_widget_validate_async (GtkWidget *widget, GCancellable *cancel, GAsyncReadyCallback callback, gpointer data)
{
  g_autoptr (GTask) task = g_task_new (widget, cancel, callback, data);
  if (g_task_return_error_if_cancelled (task))
    return;
  MeshJavaWidgetStatus status = mesh_java_settings_widget_status (widget);
  if (status == MESH_JAVA_WIDGET_VALID)
    {
      g_task_return_int (task, MESH_JAVA_VALIDATE_READY);
      return;
    }
  if (status == MESH_JAVA_WIDGET_PENDING || !root_window (widget))
    {
      g_task_return_int (task, MESH_JAVA_VALIDATE_BLOCKED);
      return;
    }
  const gchar *args[] = { mesh_build_config.launcher_name, NULL };
  g_autofree gchar *body = mesh_format (C_ ("JavaSettingsWidget|", "You didn't select a Java version or selected something that doesn't work.\n"
                                                                   "%1 will not be able to start Minecraft.\n"
                                                                   "Do you wish to proceed without any Java?\n\n"
                                                                   "You can change the Java version in the settings later.\n"),
                                        args);
  AdwAlertDialog *dialog = ADW_ALERT_DIALOG (adw_alert_dialog_new (C_ ("JavaSettingsWidget|", "No Java version selected"), body));
  adw_alert_dialog_add_responses (dialog, "no", _ ("No"), "yes", _ ("Yes"), NULL);
  adw_alert_dialog_set_close_response (dialog, "no");
  adw_alert_dialog_set_default_response (dialog, "no");
  adw_alert_dialog_choose (dialog, widget, cancel, validation_answered, g_steal_pointer (&task));
}

MeshJavaValidation
mesh_java_settings_widget_validate_finish (GtkWidget *widget, GAsyncResult *result, GError **error)
{
  g_return_val_if_fail (g_task_is_valid (result, widget), MESH_JAVA_VALIDATE_BLOCKED);
  gint status = g_task_propagate_int (G_TASK (result), error);
  return status < 0 ? MESH_JAVA_VALIDATE_BLOCKED : (MeshJavaValidation) status;
}
