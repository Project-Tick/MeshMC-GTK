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
#include "mesh-icon-utils.h"

typedef struct
{
  GtkWidget *form;
  GtkWidget *pages;
  GtkDropDown *directory;
  GtkWidget *create;
  MeshIconList *icons;
  MeshSettings *settings;
  MeshInstanceTask *task;
  GTask *completion;
  GCancellable *preparing;
  gchar *suggested_name;
  gchar *suggested_icon_file;
  gchar *suggested_icon_name;
  gboolean updating;
  gboolean name_edited;
} NewInstanceDialog;

static NewInstanceDialog *
dialog_widgets (GtkWindow *window)
{
  return g_object_get_data (G_OBJECT (window), "mesh-new-instance");
}

static void
free_dialog (gpointer data)
{
  NewInstanceDialog *view = data;
  if (view->completion)
    {
      g_task_return_pointer (view->completion, NULL, NULL);
      g_object_unref (view->completion);
    }
  g_object_unref (view->icons);
  g_clear_object (&view->preparing);
  g_clear_object (&view->settings);
  g_clear_object (&view->task);
  g_free (view->suggested_name);
  g_free (view->suggested_icon_file);
  g_free (view->suggested_icon_name);
  g_free (view);
}

static gchar *
name_for (NewInstanceDialog *view)
{
  GtkEditable *entry = mesh_instance_identity_name_entry (view->form);
  gchar *name = g_strstrip (g_strdup (gtk_editable_get_text (entry)));
  if (!*name && view->suggested_name && *view->suggested_name)
    {
      g_free (name);
      name = g_strstrip (g_strdup (view->suggested_name));
    }
  return name;
}

static void
update_create (NewInstanceDialog *view)
{
  g_autofree gchar *name = name_for (view);
  gtk_widget_set_sensitive (view->create, view->task && *name && !view->preparing);
}

static void
name_changed (GtkEditable *entry, GtkWindow *window)
{
  (void) entry;
  NewInstanceDialog *view = dialog_widgets (window);
  if (!view->updating)
    view->name_edited = TRUE;
  update_create (view);
}

static void
reset_name (GtkButton *button, GtkWindow *window)
{
  (void) button;
  NewInstanceDialog *view = dialog_widgets (window);
  view->updating = TRUE;
  view->name_edited = FALSE;
  gtk_editable_set_text (mesh_instance_identity_name_entry (view->form), view->suggested_name ? view->suggested_name : "");
  view->updating = FALSE;
}

static gboolean
import_icon (GtkWindow *window)
{
  NewInstanceDialog *view = dialog_widgets (window);
  if (!view->suggested_icon_file)
    return TRUE;
  g_autoptr (GError) error = NULL;
  g_autofree gchar *key = mesh_icon_list_install_unique (view->icons, view->suggested_icon_file, view->suggested_icon_name, &error);
  if (!key)
    {
      mesh_custom_message_box_show (GTK_WIDGET (window), C_ ("IconPickerDialog|", "Add Icon"), error->message);
      return FALSE;
    }
  mesh_instance_identity_set_icon (view->form, key);
  g_clear_pointer (&view->suggested_icon_file, g_free);
  g_clear_pointer (&view->suggested_icon_name, g_free);
  return TRUE;
}

static void
before_picker (GtkWidget *form, gpointer data)
{
  (void) form;
  import_icon (GTK_WINDOW (data));
}

typedef struct
{
  MeshInstancePrepare prepare;
  gpointer data;
  GDestroyNotify destroy;
} PrepareInstance;

static void
free_prepare (gpointer data)
{
  PrepareInstance *hook = data;
  if (hook->destroy)
    hook->destroy (hook->data);
  g_free (hook);
}

void
mesh_new_instance_dialog_set_prepare (MeshInstanceTask *task, MeshInstancePrepare prepare, gpointer data, GDestroyNotify destroy)
{
  PrepareInstance *hook = g_new0 (PrepareInstance, 1);
  *hook = (PrepareInstance){ prepare, data, destroy };
  g_object_set_data_full (G_OBJECT (task), "mesh-new-instance-prepare", hook, free_prepare);
}

static void
finish_accept (GtkWindow *window, MeshInstanceTask *task)
{
  NewInstanceDialog *view = dialog_widgets (window);
  g_autoptr (GTask) completion = g_steal_pointer (&view->completion);
  if (completion)
    {
      g_task_return_pointer (completion, g_object_ref (task), g_object_unref);
      gtk_window_close (window);
    }
}

static void
prepared (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) source;
  g_autoptr (GtkWindow) window = data;
  NewInstanceDialog *view = dialog_widgets (window);
  g_autoptr (GError) error = NULL;
  g_autoptr (MeshInstanceTask) task = g_task_propagate_pointer (G_TASK (result), &error);
  g_clear_object (&view->preparing);
  update_create (view);
  if (!view->completion)
    return;
  if (task)
    finish_accept (window, task);
  else if (error && !g_error_matches (error, G_IO_ERROR, G_IO_ERROR_CANCELLED))
    mesh_custom_message_box_show (GTK_WIDGET (window), _ ("Error"), error->message);
}

static void
accept (GtkButton *button, GtkWindow *window)
{
  (void) button;
  NewInstanceDialog *view = dialog_widgets (window);
  g_autofree gchar *name = name_for (view);
  if (!view->task || !*name || !view->completion || view->preparing)
    return;
  g_autoptr (GError) error = NULL;
  if (!mesh_page_container_save (view->pages, &error))
    {
      if (error)
        mesh_custom_message_box_show (GTK_WIDGET (window), _ ("Error"), error->message);
      return;
    }
  if (!import_icon (window))
    return;
  g_autoptr (MeshInstanceIdentity) identity = mesh_instance_identity_read (view->form);
  GtkStringObject *selected = gtk_drop_down_get_selected_item (view->directory);
  const gchar *path = selected ? gtk_string_object_get_string (selected) : NULL;
  const MeshInstanceTaskOptions *previous = mesh_instance_task_options (view->task);
  const MeshInstanceTaskOptions options = {
    .staging_path = previous->staging_path,
    .override_instance = previous->override_instance,
    .name = name,
    .group = identity->group,
    .icon = identity->icon_key,
    .target_directory = path,
  };
  mesh_instance_task_configure (view->task, &options);
  if (path && view->settings && mesh_settings_contains (view->settings, "LastUsedInstDirForNewInstance"))
    mesh_settings_set (view->settings, "LastUsedInstDirForNewInstance", g_variant_new_string (path), NULL);
  PrepareInstance *hook = g_object_get_data (G_OBJECT (view->task), "mesh-new-instance-prepare");
  if (hook)
    {
      view->preparing = g_cancellable_new ();
      update_create (view);
      hook->prepare (window, view->task, hook->data, view->preparing, prepared, g_object_ref (window));
    }
  else
    finish_accept (window, view->task);
}

static void
help (GtkButton *button, GtkWindow *window)
{
  g_autoptr (GError) error = NULL;
  if (!mesh_page_container_help (dialog_widgets (window)->pages, &error) && error)
    mesh_custom_message_box_show (GTK_WIDGET (button), _ ("Error"), error->message);
}

static gboolean
close_requested (GtkWindow *window, gpointer data)
{
  (void) data;
  if (mesh_gui_close_visible_dialog (window))
    return TRUE;
  NewInstanceDialog *view = dialog_widgets (window);
  if (view->preparing)
    g_cancellable_cancel (view->preparing);
  mesh_gui_save_window_geometry (window, view->settings, "NewInstanceGeometry", NULL);
  g_autoptr (GTask) completion = g_steal_pointer (&view->completion);
  if (completion)
    g_task_return_pointer (completion, NULL, NULL);
  return FALSE;
}

static void
folder_setup (GtkSignalListItemFactory *factory, GtkListItem *item, gpointer data)
{
  (void) factory;
  (void) data;
  GtkWidget *label = gtk_label_new (NULL);
  gtk_label_set_xalign (GTK_LABEL (label), 0);
  gtk_label_set_ellipsize (GTK_LABEL (label), PANGO_ELLIPSIZE_MIDDLE);
  gtk_list_item_set_child (item, label);
}

static void
folder_bind (GtkSignalListItemFactory *factory, GtkListItem *item, gpointer data)
{
  (void) factory;
  (void) data;
  GtkWidget *label = gtk_list_item_get_child (item);
  const gchar *path = gtk_string_object_get_string (GTK_STRING_OBJECT (gtk_list_item_get_item (item)));
  gtk_label_set_text (GTK_LABEL (label), path);
  gtk_widget_set_tooltip_text (label, path);
}

GtkWindow *
mesh_new_instance_dialog_new (GtkWindow *parent, MeshInstanceList *instances, MeshIconList *icons, MeshSettings *settings, const gchar *initial_group)
{
  GtkWindow *window = GTK_WINDOW (adw_window_new ());
  gtk_window_set_modal (window, TRUE);
  gtk_window_set_transient_for (window, parent);
  gtk_window_set_destroy_with_parent (window, TRUE);
  gtk_window_set_title (window, C_ ("NewInstanceDialog|", "New Instance"));
  gtk_window_set_default_size (window, 730, 520);

  NewInstanceDialog *view = g_new0 (NewInstanceDialog, 1);
  view->icons = g_object_ref (icons);
  view->settings = settings ? g_object_ref (settings) : NULL;
  g_object_set_data_full (G_OBJECT (window), "mesh-new-instance", view, free_dialog);
  g_signal_connect (window, "close-request", G_CALLBACK (close_requested), NULL);
  GtkShortcutController *keys = GTK_SHORTCUT_CONTROLLER (gtk_shortcut_controller_new ());
  gtk_shortcut_controller_set_scope (keys, GTK_SHORTCUT_SCOPE_GLOBAL);
  gtk_shortcut_controller_add_shortcut (keys, gtk_shortcut_new (gtk_keyval_trigger_new (GDK_KEY_Escape, 0),
                                                                gtk_named_action_new ("window.close")));
  gtk_widget_add_controller (GTK_WIDGET (window), GTK_EVENT_CONTROLLER (keys));

  AdwHeaderBar *header;
  view->pages = mesh_page_container_new_navigation (window, gtk_window_get_title (window), &header);
  adw_header_bar_set_show_start_title_buttons (header, FALSE);
  adw_header_bar_set_show_end_title_buttons (header, FALSE);
  mesh_page_container_set_adaptive_size (view->pages);
  MeshThemeManager *themes = mesh_gui_window_theme (parent);
  mesh_gui_set_window_theme (window, themes);
  mesh_page_container_set_theme (view->pages, themes);
  adw_window_set_content (ADW_WINDOW (window), view->pages);

  GPtrArray *roots = mesh_instance_list_roots (instances);
  GtkStringList *folders = gtk_string_list_new (NULL);
  for (guint i = 0; i < roots->len; ++i)
    gtk_string_list_append (folders, roots->pdata[i]);
  view->directory = GTK_DROP_DOWN (gtk_drop_down_new (G_LIST_MODEL (folders), NULL));
  g_autoptr (GtkListItemFactory) folder_factory = gtk_signal_list_item_factory_new ();
  g_signal_connect (folder_factory, "setup", G_CALLBACK (folder_setup), NULL);
  g_signal_connect (folder_factory, "bind", G_CALLBACK (folder_bind), NULL);
  gtk_drop_down_set_factory (view->directory, folder_factory);
  if (settings && mesh_settings_contains (settings, "LastUsedInstDirForNewInstance"))
    {
      g_autoptr (GVariant) previous = mesh_settings_get (settings, "LastUsedInstDirForNewInstance");
      guint index = 0;
      if (previous && g_variant_is_of_type (previous, G_VARIANT_TYPE_STRING) &&
          g_ptr_array_find_with_equal_func (roots, g_variant_get_string (previous, NULL), g_str_equal, &index))
        gtk_drop_down_set_selected (view->directory, index);
    }
  view->form = mesh_instance_identity_form_new (instances, icons, settings, "", initial_group, "default");
  mesh_instance_identity_before_icon_picker (view->form, before_picker, window);
  if (roots->len > 1)
    {
      GtkWidget *label = gtk_label_new (C_ ("NewInstanceDialog|", "Folder:"));
      gtk_label_set_xalign (GTK_LABEL (label), 0);
      gtk_label_set_mnemonic_widget (GTK_LABEL (label), GTK_WIDGET (view->directory));
      gtk_grid_attach (GTK_GRID (view->form), label, 1, 2, 1, 1);
    }
  gtk_widget_set_visible (GTK_WIDGET (view->directory), roots->len > 1);
  gtk_widget_set_hexpand (GTK_WIDGET (view->directory), TRUE);
  gtk_grid_attach (GTK_GRID (view->form), GTK_WIDGET (view->directory), 2, 2, 2, 1);
  GtkWidget *reset = gtk_button_new_with_label (C_ ("NewInstanceDialog|", "Reset"));
  gtk_grid_attach (GTK_GRID (view->form), reset, 3, 0, 1, 1);
  g_signal_connect_object (reset, "clicked", G_CALLBACK (reset_name), window, 0);
  mesh_page_container_prepend_content (view->pages, view->form);
  GtkEditable *name = mesh_instance_identity_name_entry (view->form);
  g_signal_connect_object (name, "changed", G_CALLBACK (name_changed), window, 0);

  GtkWidget *cancel = gtk_button_new_with_label (_ ("Cancel"));
  adw_header_bar_pack_start (header, cancel);
  GtkWidget *help_button = gtk_button_new_from_icon_name ("help-browser-symbolic");
  gtk_widget_set_tooltip_text (help_button, _ ("Help"));
  gtk_accessible_update_property (GTK_ACCESSIBLE (help_button), GTK_ACCESSIBLE_PROPERTY_LABEL, _ ("Help"), -1);
  view->create = gtk_button_new_with_label (_ ("Create"));
  gtk_widget_add_css_class (view->create, "suggested-action");
  gtk_widget_set_sensitive (view->create, FALSE);
  adw_header_bar_pack_end (header, view->create);
  adw_header_bar_pack_end (header, help_button);
  gtk_window_set_default_widget (window, view->create);
  g_signal_connect_object (help_button, "clicked", G_CALLBACK (help), window, 0);
  g_signal_connect_object (cancel, "clicked", G_CALLBACK (gtk_window_close), window, G_CONNECT_SWAPPED);
  g_signal_connect_object (view->create, "clicked", G_CALLBACK (accept), window, 0);

  mesh_gui_restore_window_geometry (window, settings, "NewInstanceGeometry");
  return window;
}

void
mesh_new_instance_dialog_add_page (GtkWindow *window, const MeshPageSpec *page)
{
  mesh_page_container_add (dialog_widgets (window)->pages, page);
}

void
mesh_new_instance_dialog_suggest (GtkWindow *window, const gchar *name, MeshInstanceTask *task)
{
  NewInstanceDialog *view = dialog_widgets (window);
  g_set_object (&view->task, task);
  g_set_str (&view->suggested_name, name);
  GtkEditable *entry = mesh_instance_identity_name_entry (view->form);
  gtk_entry_set_placeholder_text (GTK_ENTRY (entry), name);
  if (!view->name_edited)
    reset_name (NULL, window);
  if (!task)
    mesh_new_instance_dialog_suggest_icon (window, "default");
  update_create (view);
}

void
mesh_new_instance_dialog_suggest_icon (GtkWindow *window, const gchar *key)
{
  NewInstanceDialog *view = dialog_widgets (window);
  g_clear_pointer (&view->suggested_icon_file, g_free);
  g_clear_pointer (&view->suggested_icon_name, g_free);
  mesh_instance_identity_set_icon (view->form, key);
}

void
mesh_new_instance_dialog_suggest_icon_file (GtkWindow *window, const gchar *path, const gchar *key)
{
  NewInstanceDialog *view = dialog_widgets (window);
  g_autoptr (GdkPaintable) icon = mesh_icon_from_file (path);
  if (icon)
    {
      g_set_str (&view->suggested_icon_file, path);
      g_set_str (&view->suggested_icon_name, key);
      mesh_instance_identity_set_icon_preview (view->form, icon);
    }
}

void
mesh_new_instance_dialog_choose (GtkWindow *window, const gchar *page, GAsyncReadyCallback callback, gpointer data)
{
  NewInstanceDialog *view = dialog_widgets (window);
  g_return_if_fail (view->completion == NULL);
  view->completion = g_task_new (NULL, NULL, callback, data);
  mesh_page_container_select (view->pages, page);
  gtk_window_present (window);
}

MeshInstanceTask *
mesh_new_instance_dialog_finish (GAsyncResult *result, GError **error)
{
  return g_task_propagate_pointer (G_TASK (result), error);
}
