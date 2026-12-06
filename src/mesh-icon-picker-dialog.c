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

#include <string.h>

#include "mesh-desktop-services.h"
#include "mesh-dialogs.h"
#include "mesh-icon-utils.h"

typedef struct
{
  MeshIconList *icons;
  MeshSettings *settings;
  GtkSingleSelection *selection;
  GtkGridView *grid;
  GtkWidget *remove;
  GtkWidget *rename;
  GtkWidget *set_default;
  gchar *initial;
} Picker;

static Picker *
picker (AdwAlertDialog *dialog)
{
  return g_object_get_data (G_OBJECT (dialog), "mesh-icon-picker");
}

static void
picker_free (gpointer data)
{
  Picker *view = data;
  g_object_unref (view->icons);
  g_clear_object (&view->settings);
  g_free (view->initial);
  g_free (view);
}

static MeshIcon *
selected_icon (Picker *view)
{
  return gtk_single_selection_get_selected_item (view->selection);
}

static void
update_buttons (AdwAlertDialog *dialog)
{
  Picker *view = picker (dialog);
  MeshIcon *icon = selected_icon (view);
  const gchar *key = icon ? mesh_icon_key (icon) : NULL;
  gboolean custom = icon && !mesh_icon_is_builtin (icon) && mesh_icon_path (icon);
  const gchar *default_key = mesh_icon_list_default_key (view->icons);
  gtk_widget_set_sensitive (view->remove, custom);
  gtk_widget_set_sensitive (view->rename, custom);
  gtk_widget_set_sensitive (view->set_default, icon && g_strcmp0 (key, default_key ? default_key : "logo") != 0);
  adw_alert_dialog_set_response_enabled (dialog, "ok", icon != NULL);
}

static void
selection_changed (GtkSingleSelection *selection, GParamSpec *property, AdwAlertDialog *dialog)
{
  (void) selection;
  (void) property;
  update_buttons (dialog);
}

static void
icons_changed (MeshIconList *icons, const gchar *key, AdwAlertDialog *dialog)
{
  (void) icons;
  (void) key;
  update_buttons (dialog);
}

static void
select_key (AdwAlertDialog *dialog, const gchar *key)
{
  Picker *view = picker (dialog);
  if (!key || g_str_equal (key, "default"))
    {
      key = mesh_icon_list_default_key (view->icons);
      if (!key)
        key = "logo";
    }
  GListModel *items = mesh_icon_list_model (view->icons);
  const guint count = g_list_model_get_n_items (items);
  for (guint i = 0; i < count; ++i)
    {
      g_autoptr (MeshIcon) icon = g_list_model_get_item (items, i);
      if (g_strcmp0 (mesh_icon_key (icon), key) == 0)
        {
          gtk_single_selection_set_selected (view->selection, i);
          if (gtk_widget_get_mapped (GTK_WIDGET (view->grid)))
            gtk_grid_view_scroll_to (view->grid, i, GTK_LIST_SCROLL_NONE, NULL);
          return;
        }
    }
}

static void
focus_selection (GtkWidget *widget, AdwAlertDialog *dialog)
{
  guint position = gtk_single_selection_get_selected (picker (dialog)->selection);
  if (position != GTK_INVALID_LIST_POSITION)
    gtk_grid_view_scroll_to (GTK_GRID_VIEW (widget), position, GTK_LIST_SCROLL_FOCUS, NULL);
}

static void
icon_renamed (MeshIconList *icons, const gchar *old_key, const gchar *key, AdwAlertDialog *dialog)
{
  (void) icons;
  (void) old_key;
  select_key (dialog, key);
}

static void
install_icon (AdwAlertDialog *dialog, GFile *file)
{
  g_autofree gchar *path = g_file_get_path (file);
  g_autoptr (GError) error = NULL;
  if (!path)
    return;
  if (!mesh_icon_list_install (picker (dialog)->icons, path, NULL, &error))
    {
      mesh_custom_message_box_show (GTK_WIDGET (dialog), C_ ("IconPickerDialog|", "Add Icon"), error->message);
      return;
    }
  g_autofree gchar *key = g_path_get_basename (path);
  gchar *extension = strchr (key, '.');
  if (extension)
    *extension = '\0';
  select_key (dialog, key);
}

static void
files_chosen (GObject *source, GAsyncResult *result, gpointer data)
{
  GWeakRef *weak = data;
  g_autoptr (AdwAlertDialog) dialog = g_weak_ref_get (weak);
  g_weak_ref_clear (weak);
  g_free (weak);
  g_autoptr (GListModel) files = gtk_file_dialog_open_multiple_finish (GTK_FILE_DIALOG (source), result, NULL);
  if (!dialog || !files)
    return;
  for (guint i = 0; i < g_list_model_get_n_items (files); ++i)
    {
      g_autoptr (GFile) file = g_list_model_get_item (files, i);
      install_icon (dialog, file);
    }
}

static void
add_icons (GtkButton *button, AdwAlertDialog *dialog)
{
  (void) button;
  g_autoptr (GtkFileDialog) chooser = gtk_file_dialog_new ();
  gtk_file_dialog_set_title (chooser, C_ ("IconPickerDialog|", "Select Icons"));
  g_autoptr (GListStore) filters = g_list_store_new (GTK_TYPE_FILE_FILTER);
  g_autoptr (GtkFileFilter) filter = mesh_icon_file_filter ();
  g_list_store_append (filters, filter);
  gtk_file_dialog_set_filters (chooser, G_LIST_MODEL (filters));
  GWeakRef *weak = g_new0 (GWeakRef, 1);
  g_weak_ref_init (weak, dialog);
  GtkRoot *root = gtk_widget_get_root (GTK_WIDGET (dialog));
  gtk_file_dialog_open_multiple (chooser, GTK_IS_WINDOW (root) ? GTK_WINDOW (root) : NULL, NULL, files_chosen, weak);
}

static gboolean
drop_icons (GtkDropTarget *target, const GValue *value, gdouble x, gdouble y, AdwAlertDialog *dialog)
{
  (void) target;
  (void) x;
  (void) y;
  GdkFileList *files = g_value_get_boxed (value);
  if (!files)
    return FALSE;
  g_autoptr (GSList) paths = gdk_file_list_get_files (files);
  for (GSList *path = paths; path; path = path->next)
    install_icon (dialog, path->data);
  return paths != NULL;
}

static void
remove_icon (GtkButton *button, AdwAlertDialog *dialog)
{
  (void) button;
  Picker *view = picker (dialog);
  MeshIcon *icon = selected_icon (view);
  if (!icon || !gtk_widget_get_sensitive (view->remove))
    return;
  g_autofree gchar *key = g_strdup (mesh_icon_key (icon));
  g_autoptr (GError) error = NULL;
  if (!mesh_icon_list_delete (view->icons, key, &error))
    mesh_custom_message_box_show (GTK_WIDGET (dialog), C_ ("IconPickerDialog|", "Remove Icon"), error->message);
}

static void
rename_icon (GtkButton *button, AdwAlertDialog *dialog)
{
  (void) button;
  Picker *view = picker (dialog);
  MeshIcon *icon = selected_icon (view);
  if (icon && gtk_widget_get_sensitive (view->rename))
    mesh_icon_picker_model_edit (gtk_grid_view_get_factory (view->grid), mesh_icon_key (icon));
}

static void
set_default (GtkButton *button, AdwAlertDialog *dialog)
{
  (void) button;
  Picker *view = picker (dialog);
  MeshIcon *icon = selected_icon (view);
  if (!icon)
    return;
  const gchar *key = mesh_icon_key (icon);
  if (view->settings && mesh_settings_contains (view->settings, "DefaultInstanceIcon"))
    {
      g_autoptr (GError) error = NULL;
      if (!mesh_settings_set (view->settings, "DefaultInstanceIcon", g_variant_new_string (g_str_equal (key, "logo") ? "" : key), &error))
        {
          mesh_custom_message_box_show (GTK_WIDGET (dialog), C_ ("IconPickerDialog|", "Set as Default"), error->message);
          return;
        }
    }
  mesh_icon_list_set_default (view->icons, key);
}

static void
open_folder (GtkButton *button, AdwAlertDialog *dialog)
{
  (void) button;
  g_autoptr (GError) error = NULL;
  if (!mesh_desktop_open_directory (mesh_icon_list_directory (picker (dialog)->icons), &error))
    mesh_custom_message_box_show (GTK_WIDGET (dialog), C_ ("IconPickerDialog|", "Open Folder"), error->message);
}

static gboolean
key_pressed (GtkEventControllerKey *controller, guint key, guint code, GdkModifierType modifiers, AdwAlertDialog *dialog)
{
  (void) controller;
  (void) code;
  if (modifiers & (GDK_CONTROL_MASK | GDK_ALT_MASK | GDK_SUPER_MASK))
    return FALSE;
  if (key == GDK_KEY_Delete)
    remove_icon (NULL, dialog);
  else if (key == GDK_KEY_F2)
    rename_icon (NULL, dialog);
  else if (key == GDK_KEY_plus || key == GDK_KEY_KP_Add)
    add_icons (NULL, dialog);
  else
    return FALSE;
  return TRUE;
}

static void
activated (GtkGridView *grid, guint position, AdwAlertDialog *dialog)
{
  (void) grid;
  gtk_single_selection_set_selected (picker (dialog)->selection, position);
  GtkWidget *button = adw_dialog_get_default_widget (ADW_DIALOG (dialog));
  if (GTK_IS_BUTTON (button) && gtk_widget_is_sensitive (button))
    g_signal_emit_by_name (button, "clicked");
}

static void
answered (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (GTask) task = data;
  AdwAlertDialog *dialog = ADW_ALERT_DIALOG (source);
  const gchar *response = adw_alert_dialog_choose_finish (dialog, result);
  if (g_task_return_error_if_cancelled (task))
    return;
  Picker *view = picker (dialog);
  MeshIcon *icon = g_strcmp0 (response, "ok") == 0 ? selected_icon (view) : NULL;
  const gchar *key = icon ? mesh_icon_key (icon) : NULL;
  const gchar *default_key = mesh_icon_list_default_key (view->icons);
  if (key && g_strcmp0 (view->initial, "default") == 0 && g_strcmp0 (key, default_key ? default_key : "logo") == 0)
    key = "default";
  g_task_return_pointer (task, g_strdup (key), g_free);
}

static GtkWidget *
button_new (GtkFlowBox *buttons, const gchar *title, GCallback action, AdwAlertDialog *dialog)
{
  GtkWidget *button = gtk_button_new_with_label (g_dpgettext2 (GETTEXT_PACKAGE, "IconPickerDialog|", title));
  gtk_flow_box_append (buttons, button);
  g_signal_connect_object (button, "clicked", action, dialog, 0);
  return button;
}

void
mesh_icon_picker_dialog_choose (GtkWidget *parent, MeshIconList *icons, MeshSettings *settings, const gchar *initial, GCancellable *cancel, GAsyncReadyCallback callback, gpointer data)
{
  g_autoptr (GTask) task = g_task_new (NULL, cancel, callback, data);
  if (g_task_return_error_if_cancelled (task))
    return;
  AdwAlertDialog *dialog = ADW_ALERT_DIALOG (adw_alert_dialog_new (C_ ("IconPickerDialog|", "Pick icon"), NULL));
  adw_dialog_set_content_width (ADW_DIALOG (dialog), 630);
  Picker *view = g_new0 (Picker, 1);
  view->icons = g_object_ref (icons);
  view->settings = settings ? g_object_ref (settings) : NULL;
  view->initial = g_strdup (initial);
  g_object_set_data_full (G_OBJECT (dialog), "mesh-icon-picker", view, picker_free);

  GtkWidget *content = gtk_box_new (GTK_ORIENTATION_VERTICAL, 8);
  GtkWidget *scroll = gtk_scrolled_window_new ();
  gtk_scrolled_window_set_min_content_height (GTK_SCROLLED_WINDOW (scroll), 144);
  gtk_scrolled_window_set_max_content_height (GTK_SCROLLED_WINDOW (scroll), 300);
  gtk_scrolled_window_set_propagate_natural_height (GTK_SCROLLED_WINDOW (scroll), TRUE);
  gtk_scrolled_window_set_policy (GTK_SCROLLED_WINDOW (scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
  view->selection = gtk_single_selection_new (g_object_ref (mesh_icon_list_model (icons)));
  GtkListItemFactory *factory = mesh_icon_picker_model_factory (icons);
  view->grid = GTK_GRID_VIEW (gtk_grid_view_new (GTK_SELECTION_MODEL (view->selection), factory));
  gtk_grid_view_set_single_click_activate (view->grid, FALSE);
  gtk_grid_view_set_min_columns (view->grid, 2);
  gtk_grid_view_set_max_columns (view->grid, 12);
  gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (scroll), GTK_WIDGET (view->grid));
  gtk_box_append (GTK_BOX (content), scroll);
  g_signal_connect_object (view->grid, "activate", G_CALLBACK (activated), dialog, 0);
  g_signal_connect_object (view->grid, "map", G_CALLBACK (focus_selection), dialog, 0);

  GtkFlowBox *controls = GTK_FLOW_BOX (gtk_flow_box_new ());
  gtk_flow_box_set_selection_mode (controls, GTK_SELECTION_NONE);
  gtk_flow_box_set_column_spacing (controls, 6);
  gtk_flow_box_set_row_spacing (controls, 4);
  button_new (controls, NC_ ("IconPickerDialog|", "Add Icon"), G_CALLBACK (add_icons), dialog);
  view->remove = button_new (controls, NC_ ("IconPickerDialog|", "Remove Icon"), G_CALLBACK (remove_icon), dialog);
  view->rename = button_new (controls, NC_ ("IconPickerDialog|", "Rename Icon"), G_CALLBACK (rename_icon), dialog);
  view->set_default = button_new (controls, NC_ ("IconPickerDialog|", "Set as Default"), G_CALLBACK (set_default), dialog);
  gtk_widget_set_tooltip_text (view->set_default, C_ ("IconPickerDialog|", "Show this icon for new instances, and for instances without an icon of their own."));
  button_new (controls, NC_ ("IconPickerDialog|", "Open Folder"), G_CALLBACK (open_folder), dialog);
  gtk_box_append (GTK_BOX (content), GTK_WIDGET (controls));
  adw_alert_dialog_set_extra_child (dialog, content);

  adw_alert_dialog_add_responses (dialog, "cancel", _ ("Cancel"), "ok", _ ("OK"), NULL);
  adw_alert_dialog_set_close_response (dialog, "cancel");
  adw_alert_dialog_set_default_response (dialog, "ok");
  adw_alert_dialog_set_response_appearance (dialog, "ok", ADW_RESPONSE_SUGGESTED);
  GtkDropTarget *drop = gtk_drop_target_new (GDK_TYPE_FILE_LIST, GDK_ACTION_COPY);
  g_signal_connect_object (drop, "drop", G_CALLBACK (drop_icons), dialog, 0);
  gtk_widget_add_controller (GTK_WIDGET (view->grid), GTK_EVENT_CONTROLLER (drop));
  GtkEventController *keys = gtk_event_controller_key_new ();
  g_signal_connect_object (keys, "key-pressed", G_CALLBACK (key_pressed), dialog, 0);
  gtk_widget_add_controller (GTK_WIDGET (view->grid), keys);
  g_signal_connect_object (icons, "icon-updated", G_CALLBACK (icons_changed), dialog, 0);
  g_signal_connect_object (icons, "icon-renamed", G_CALLBACK (icon_renamed), dialog, 0);
  g_signal_connect_object (view->selection, "notify::selected-item", G_CALLBACK (selection_changed), dialog, 0);
  select_key (dialog, initial);
  update_buttons (dialog);
  adw_alert_dialog_choose (dialog, parent, cancel, answered, g_steal_pointer (&task));
}

gchar *
mesh_icon_picker_dialog_finish (GAsyncResult *result, GError **error)
{
  return g_task_propagate_pointer (G_TASK (result), error);
}
