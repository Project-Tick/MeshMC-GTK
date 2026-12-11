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
#include "mesh-export-to-zip-task.h"
#include "mesh-file-ignore-proxy.h"
#include "mesh-zip.h"

typedef struct
{
  MeshInstance *instance;
  MeshIconList *icons;
  MeshFileIgnore *filter;
  GtkColumnView *view;
  GtkWidget *save;
  gchar *ignore_path;
  gboolean busy;
} ExportInstance;

typedef struct
{
  MeshFileIgnore *filter;
  gchar *root;
  gchar *output;
  gchar *name;
  gchar *icon;
  gchar *icon_name;
} ZipExport;

static ExportInstance *
export_view (GtkWindow *window)
{
  return g_object_get_data (G_OBJECT (window), "mesh-export-instance");
}

static void
view_free (gpointer data)
{
  ExportInstance *view = data;
  g_object_unref (view->instance);
  g_clear_object (&view->icons);
  g_object_unref (view->filter);
  g_free (view->ignore_path);
  g_free (view);
}

static void
zip_export_free (gpointer data)
{
  ZipExport *job = data;
  g_object_unref (job->filter);
  g_free (job->root);
  g_free (job->output);
  g_free (job->name);
  g_free (job->icon);
  g_free (job->icon_name);
  g_free (job);
}

static void
check_state (MeshFileIgnore *filter, GtkListItem *item)
{
  GtkTreeListRow *row = gtk_list_item_get_item (item);
  if (!row)
    return;
  GtkTreeExpander *expander = GTK_TREE_EXPANDER (gtk_list_item_get_child (item));
  GtkCheckButton *check = GTK_CHECK_BUTTON (gtk_tree_expander_get_child (expander));
  g_autoptr (MeshExportFile) file = gtk_tree_list_row_get_item (row);
  MeshExportState state = mesh_file_ignore_state (filter, mesh_export_file_path (file));
  g_object_set_data (G_OBJECT (check), "mesh-state-sync", GINT_TO_POINTER (1));
  gtk_check_button_set_inconsistent (check, state == MESH_EXPORT_PARTIAL);
  gtk_check_button_set_active (check, state != MESH_EXPORT_EXCLUDED);
  g_object_set_data (G_OBJECT (check), "mesh-state-sync", NULL);
}

static void
filter_changed (MeshFileIgnore *filter, const gchar *relative, GtkListItem *item)
{
  (void) relative;
  check_state (filter, item);
}

static void
file_toggled (GtkCheckButton *check, GtkListItem *item)
{
  if (g_object_get_data (G_OBJECT (check), "mesh-state-sync"))
    return;
  MeshFileIgnore *filter = g_object_get_data (G_OBJECT (item), "mesh-export-filter");
  GtkTreeListRow *row = gtk_list_item_get_item (item);
  if (!row)
    return;
  g_autoptr (MeshExportFile) file = gtk_tree_list_row_get_item (row);
  g_autoptr (GError) error = NULL;
  if (!mesh_file_ignore_set_state (filter, mesh_export_file_path (file),
                                   gtk_check_button_get_active (check) ? MESH_EXPORT_INCLUDED : MESH_EXPORT_EXCLUDED, &error))
    {
      check_state (filter, item);
      mesh_custom_message_box_show (GTK_WIDGET (check), C_ ("ExportInstanceDialog|", "Error"), error->message);
    }
}

static void
name_setup (GtkSignalListItemFactory *factory, GtkListItem *item, MeshFileIgnore *filter)
{
  (void) factory;
  GtkWidget *expander = gtk_tree_expander_new ();
  GtkWidget *check = gtk_check_button_new ();
  gtk_tree_expander_set_child (GTK_TREE_EXPANDER (expander), check);
  gtk_list_item_set_child (item, expander);
  g_object_set_data_full (G_OBJECT (item), "mesh-export-filter", g_object_ref (filter), g_object_unref);
  g_signal_connect_object (filter, "changed", G_CALLBACK (filter_changed), item, 0);
  g_signal_connect_object (check, "toggled", G_CALLBACK (file_toggled), item, 0);
}

static void
name_bind (GtkSignalListItemFactory *factory, GtkListItem *item, MeshFileIgnore *filter)
{
  (void) factory;
  GtkTreeListRow *row = gtk_list_item_get_item (item);
  g_autoptr (MeshExportFile) file = gtk_tree_list_row_get_item (row);
  GtkTreeExpander *expander = GTK_TREE_EXPANDER (gtk_list_item_get_child (item));
  gtk_tree_expander_set_list_row (expander, row);
  GtkCheckButton *check = GTK_CHECK_BUTTON (gtk_tree_expander_get_child (expander));
  gtk_check_button_set_label (check, g_file_info_get_display_name (mesh_export_file_info (file)));
  check_state (filter, item);
}

static void
name_unbind (GtkSignalListItemFactory *factory, GtkListItem *item, gpointer data)
{
  (void) factory;
  (void) data;
  gtk_tree_expander_set_list_row (GTK_TREE_EXPANDER (gtk_list_item_get_child (item)), NULL);
}

static void
size_setup (GtkSignalListItemFactory *factory, GtkListItem *item, gpointer data)
{
  (void) factory;
  (void) data;
  GtkWidget *label = gtk_label_new (NULL);
  gtk_label_set_xalign (GTK_LABEL (label), 1.0f);
  gtk_list_item_set_child (item, label);
}

static void
size_bind (GtkSignalListItemFactory *factory, GtkListItem *item, gpointer data)
{
  (void) factory;
  (void) data;
  g_autoptr (MeshExportFile) file = gtk_tree_list_row_get_item (gtk_list_item_get_item (item));
  GFileInfo *info = mesh_export_file_info (file);
  g_autofree gchar *size = g_file_info_get_file_type (info) == G_FILE_TYPE_DIRECTORY ? NULL
                                                                                     : g_format_size_full ((guint64) MAX (g_file_info_get_size (info), 0), G_FORMAT_SIZE_IEC_UNITS);
  gtk_label_set_text (GTK_LABEL (gtk_list_item_get_child (item)), size ? size : "");
}

/* Sorting is performed within each directory when creating the tree model. */
static GtkOrdering
header_compare (gconstpointer a, gconstpointer b, gpointer data)
{
  (void) a;
  (void) b;
  (void) data;
  return GTK_ORDERING_EQUAL;
}

typedef struct
{
  MeshFileIgnore *filter;
  GtkColumnViewColumn *size_column;
  gchar *relative;
} FileTreeView;

static void
tree_free (gpointer data)
{
  FileTreeView *tree = data;
  g_object_unref (tree->filter);
  g_free (tree->relative);
  g_free (tree);
}

static void
sort_changed (GtkSorter *sorter, GtkSorterChange change, GtkColumnView *view)
{
  (void) change;
  FileTreeView *data = g_object_get_data (G_OBJECT (view), "mesh-export-tree");
  GtkColumnViewSorter *sort = GTK_COLUMN_VIEW_SORTER (sorter);
  gboolean size = gtk_column_view_sorter_get_primary_sort_column (sort) == data->size_column;
  gboolean ascending = gtk_column_view_sorter_get_primary_sort_order (sort) != GTK_SORT_DESCENDING;
  GtkTreeListModel *tree = mesh_file_ignore_tree_model_at (data->filter, data->relative, size, ascending);
  for (guint i = 0; i < g_list_model_get_n_items (G_LIST_MODEL (tree)); ++i)
    {
      g_autoptr (GtkTreeListRow) row = gtk_tree_list_model_get_row (tree, i);
      g_autoptr (MeshExportFile) file = gtk_tree_list_row_get_item (row);
      if (gtk_tree_list_row_is_expandable (row) && mesh_file_ignore_should_expand (data->filter, mesh_export_file_path (file)))
        gtk_tree_list_row_set_expanded (row, TRUE);
    }
  g_autoptr (GtkNoSelection) selection = gtk_no_selection_new (G_LIST_MODEL (tree));
  gtk_column_view_set_model (view, GTK_SELECTION_MODEL (selection));
}

static void
zip_worker (GTask *task, gpointer source, gpointer data, GCancellable *cancel)
{
  (void) source;
  (void) cancel;
  ZipExport *job = data;
  g_autoptr (GError) error = NULL;
  const MeshZipEntry icon = { .name = job->icon_name, .source = job->icon };
  if (mesh_instance_export_write (job->output, job->root, job->name, mesh_file_ignore_path,
                                  job->filter, job->icon ? &icon : NULL, &error))
    g_task_return_boolean (task, TRUE);
  else
    g_task_return_error (task, g_steal_pointer (&error));
}

static void
zip_done (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) data;
  GtkWindow *window = GTK_WINDOW (source);
  ExportInstance *view = export_view (window);
  view->busy = FALSE;
  gtk_widget_set_sensitive (view->save, TRUE);
  gtk_widget_set_sensitive (GTK_WIDGET (view->view), TRUE);
  g_autoptr (GError) error = NULL;
  if (g_task_propagate_boolean (G_TASK (result), &error))
    gtk_window_close (window);
  else
    mesh_custom_message_box_show (GTK_WIDGET (window), C_ ("ExportInstanceDialog|", "Unable to export instance"), error->message);
}

static void
save_chosen (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (GtkWindow) window = data;
  ExportInstance *view = export_view (window);
  g_autoptr (GFile) file = gtk_file_dialog_save_finish (GTK_FILE_DIALOG (source), result, NULL);
  g_autofree gchar *path = file ? g_file_get_path (file) : NULL;
  if (!path)
    {
      view->busy = FALSE;
      gtk_widget_set_sensitive (view->save, TRUE);
      return;
    }
  ZipExport *job = g_new0 (ZipExport, 1);
  job->root = g_strdup (mesh_instance_root (view->instance));
  job->output = g_steal_pointer (&path);
  g_autofree gchar *name = mesh_instance_name (view->instance);
  job->name = mesh_fs_clean_filename (name, '_');
  job->filter = mesh_file_ignore_new (job->root);
  g_autoptr (GPtrArray) blocked = mesh_file_ignore_get_blocked (view->filter);
  g_ptr_array_add (blocked, NULL);
  mesh_file_ignore_set_blocked (job->filter, (const gchar *const *) blocked->pdata);
  if (view->icons)
    {
      g_autofree gchar *key = mesh_instance_icon (view->instance);
      g_autoptr (MeshIcon) icon = mesh_icon_list_find (view->icons, key);
      if (icon && !mesh_icon_is_builtin (icon))
        {
          const gchar *path = mesh_icon_path (icon);
          g_autofree gchar *filename = g_path_get_basename (path);
          const gchar *ext = strrchr (filename, '.');
          if (ext)
            {
              job->icon = g_strdup (path);
              job->icon_name = g_strconcat (mesh_icon_key (icon), ext, NULL);
            }
        }
    }
  gtk_widget_set_sensitive (GTK_WIDGET (view->view), FALSE);
  g_autoptr (GTask) task = g_task_new (window, NULL, zip_done, NULL);
  g_task_set_task_data (task, job, zip_export_free);
  g_task_run_in_thread (task, zip_worker);
}

static void
begin_save (GtkButton *button, GtkWindow *window)
{
  (void) button;
  ExportInstance *view = export_view (window);
  if (view->busy)
    return;
  view->busy = TRUE;
  gtk_widget_set_sensitive (view->save, FALSE);
  mesh_file_ignore_save (view->filter, view->ignore_path, NULL);
  g_autoptr (GtkFileDialog) chooser = gtk_file_dialog_new ();
  g_autofree gchar *name = mesh_instance_name (view->instance);
  g_autofree gchar *title = mesh_format (C_ ("ExportInstanceDialog|", "Export %1"), (const gchar *const[]){ name, NULL });
  gtk_file_dialog_set_title (chooser, title);
  g_autofree gchar *stem = mesh_fs_clean_filename (name, '_');
  g_autofree gchar *suggested = g_strconcat (stem, ".zip", NULL);
  gtk_file_dialog_set_initial_name (chooser, suggested);
  g_autoptr (GFile) home = g_file_new_for_path (g_get_home_dir ());
  gtk_file_dialog_set_initial_folder (chooser, home);
  gtk_file_dialog_save (chooser, window, NULL, save_chosen, g_object_ref (window));
}

static gboolean
close_requested (GtkWindow *window, gpointer data)
{
  (void) data;
  ExportInstance *view = export_view (window);
  if (view->busy)
    return TRUE;
  g_autoptr (GError) error = NULL;
  if (!mesh_file_ignore_save (view->filter, view->ignore_path, &error))
    g_warning ("Could not save export exclusions: %s", error->message);
  return FALSE;
}

GtkWindow *
mesh_export_instance_dialog_new (GtkWindow *parent, MeshInstance *instance, MeshIconList *icons)
{
  GtkWindow *window = GTK_WINDOW (adw_window_new ());
  gtk_window_set_transient_for (window, parent);
  gtk_window_set_destroy_with_parent (window, TRUE);
  gtk_window_set_modal (window, TRUE);
  gtk_window_set_title (window, C_ ("ExportInstanceDialog|", "Export Instance"));
  gtk_window_set_default_size (window, 650, 484);
  ExportInstance *view = g_new0 (ExportInstance, 1);
  view->instance = g_object_ref (instance);
  view->icons = icons ? g_object_ref (icons) : NULL;
  const gchar *directory = mesh_instance_root (instance);
  view->filter = mesh_file_ignore_new (directory);
  view->ignore_path = g_build_filename (directory, ".packignore", NULL);
  mesh_file_ignore_load (view->filter, view->ignore_path, NULL);
  g_object_set_data_full (G_OBJECT (window), "mesh-export-instance", view, view_free);

  GtkWidget *toolbar = adw_toolbar_view_new ();
  adw_toolbar_view_add_top_bar (ADW_TOOLBAR_VIEW (toolbar), adw_header_bar_new ());
  GtkWidget *box = gtk_box_new (GTK_ORIENTATION_VERTICAL, 8);
  gtk_widget_set_margin_start (box, 12);
  gtk_widget_set_margin_end (box, 12);
  gtk_widget_set_margin_top (box, 12);
  gtk_widget_set_margin_bottom (box, 12);
  adw_toolbar_view_set_content (ADW_TOOLBAR_VIEW (toolbar), box);
  adw_window_set_content (ADW_WINDOW (window), toolbar);

  GtkWidget *scroll = gtk_scrolled_window_new ();
  gtk_widget_set_vexpand (scroll, TRUE);
  view->view = mesh_export_file_tree_new (view->filter, NULL);
  gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (scroll), GTK_WIDGET (view->view));
  gtk_box_append (GTK_BOX (box), scroll);

  GtkWidget *buttons = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 6);
  gtk_widget_set_halign (buttons, GTK_ALIGN_END);
  GtkWidget *cancel = gtk_button_new_with_label (_ ("Cancel"));
  view->save = gtk_button_new_with_label (_ ("OK"));
  gtk_widget_add_css_class (view->save, "suggested-action");
  gtk_box_append (GTK_BOX (buttons), cancel);
  gtk_box_append (GTK_BOX (buttons), view->save);
  gtk_box_append (GTK_BOX (box), buttons);
  g_signal_connect (window, "close-request", G_CALLBACK (close_requested), NULL);
  g_signal_connect_object (cancel, "clicked", G_CALLBACK (gtk_window_close), window, G_CONNECT_SWAPPED);
  g_signal_connect_object (view->save, "clicked", G_CALLBACK (begin_save), window, 0);
  return window;
}

GtkColumnView *
mesh_export_file_tree_new (MeshFileIgnore *filter, const gchar *relative)
{
  GtkColumnView *view = GTK_COLUMN_VIEW (gtk_column_view_new (NULL));
  FileTreeView *tree = g_new0 (FileTreeView, 1);
  tree->filter = g_object_ref (filter);
  tree->relative = g_strdup (relative);
  g_object_set_data_full (G_OBJECT (view), "mesh-export-tree", tree, tree_free);
  GtkListItemFactory *name_factory = gtk_signal_list_item_factory_new ();
  g_signal_connect_object (name_factory, "setup", G_CALLBACK (name_setup), filter, 0);
  g_signal_connect_object (name_factory, "bind", G_CALLBACK (name_bind), filter, 0);
  g_signal_connect (name_factory, "unbind", G_CALLBACK (name_unbind), NULL);
  g_autoptr (GtkColumnViewColumn) name = gtk_column_view_column_new (_ ("Name"), name_factory);
  gtk_column_view_column_set_expand (name, TRUE);
  g_autoptr (GtkCustomSorter) by_name = gtk_custom_sorter_new (header_compare, NULL, NULL);
  gtk_column_view_column_set_sorter (name, GTK_SORTER (by_name));
  gtk_column_view_append_column (view, name);

  GtkListItemFactory *size_factory = gtk_signal_list_item_factory_new ();
  g_signal_connect (size_factory, "setup", G_CALLBACK (size_setup), NULL);
  g_signal_connect (size_factory, "bind", G_CALLBACK (size_bind), NULL);
  g_autoptr (GtkColumnViewColumn) size = gtk_column_view_column_new (_ ("Size"), size_factory);
  tree->size_column = size;
  g_autoptr (GtkCustomSorter) by_size = gtk_custom_sorter_new (header_compare, NULL, NULL);
  gtk_column_view_column_set_sorter (size, GTK_SORTER (by_size));
  gtk_column_view_append_column (view, size);
  GtkSorter *sorter = gtk_column_view_get_sorter (view);
  g_signal_connect_object (sorter, "changed", G_CALLBACK (sort_changed), view, 0);
  gtk_column_view_sort_by_column (view, name, GTK_SORT_ASCENDING);

  return view;
}
