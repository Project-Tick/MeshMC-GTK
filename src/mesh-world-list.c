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

#include "mesh-world-list.h"

#include "mesh-file-system.h"

struct _MeshWorldList
{
  GObject parent_instance;
  gchar *directory;
  GListStore *model;
  GFileMonitor *monitor;
};

G_DEFINE_FINAL_TYPE (MeshWorldList, mesh_world_list, G_TYPE_OBJECT)

static void
finalize (GObject *object)
{
  MeshWorldList *list = MESH_WORLD_LIST (object);
  if (list->monitor)
    g_file_monitor_cancel (list->monitor);
  g_clear_object (&list->monitor);
  g_clear_object (&list->model);
  g_free (list->directory);
  G_OBJECT_CLASS (mesh_world_list_parent_class)->finalize (object);
}

static void
mesh_world_list_class_init (MeshWorldListClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = finalize;
}

static void
mesh_world_list_init (MeshWorldList *list)
{
  list->model = g_list_store_new (MESH_TYPE_WORLD);
}

MeshWorldList *
mesh_world_list_new (const gchar *directory, GError **error)
{
  g_autoptr (MeshWorldList) list = g_object_new (MESH_TYPE_WORLD_LIST, NULL);
  list->directory = mesh_fs_absolute (directory);
  return mesh_fs_ensure_directory (list->directory, error) && mesh_world_list_reload (list, error) ? g_steal_pointer (&list) : NULL;
}

const gchar *
mesh_world_list_directory (MeshWorldList *list)
{
  return list->directory;
}

GListModel *
mesh_world_list_model (MeshWorldList *list)
{
  return G_LIST_MODEL (list->model);
}

static gint
compare_worlds (gconstpointer first, gconstpointer second)
{
  MeshWorld *left = *(MeshWorld *const *) first;
  MeshWorld *right = *(MeshWorld *const *) second;
  g_autofree gchar *a = g_utf8_casefold (mesh_world_folder (left), -1);
  g_autofree gchar *b = g_utf8_casefold (mesh_world_folder (right), -1);
  return g_utf8_collate (a, b);
}

gboolean
mesh_world_list_reload (MeshWorldList *list, GError **error)
{
  g_autoptr (GFile) dir = g_file_new_for_path (list->directory);
  g_autoptr (GFileEnumerator) entries = g_file_enumerate_children (
      dir, "standard::name,standard::type,standard::is-hidden", G_FILE_QUERY_INFO_NOFOLLOW_SYMLINKS, NULL, error);
  if (!entries)
    return FALSE;
  g_autoptr (GPtrArray) worlds = g_ptr_array_new_with_free_func (g_object_unref);
  for (;;)
    {
      g_autoptr (GError) iteration_error = NULL;
      g_autoptr (GFileInfo) info = g_file_enumerator_next_file (entries, NULL, &iteration_error);
      if (!info)
        {
          if (iteration_error)
            {
              g_propagate_error (error, g_steal_pointer (&iteration_error));
              return FALSE;
            }
          break;
        }
      if (g_file_info_get_file_type (info) != G_FILE_TYPE_DIRECTORY || g_file_info_get_is_hidden (info))
        continue;
      g_autofree gchar *path = g_build_filename (list->directory, g_file_info_get_name (info), NULL);
      MeshWorld *world = mesh_world_open (path, NULL);
      if (world)
        g_ptr_array_add (worlds, world);
    }
  g_ptr_array_sort (worlds, compare_worlds);
  g_list_store_splice (list->model, 0, g_list_model_get_n_items (G_LIST_MODEL (list->model)), worlds->pdata, worlds->len);
  return TRUE;
}

static void
directory_changed (GFileMonitor *monitor, GFile *file, GFile *other, GFileMonitorEvent event, gpointer data)
{
  (void) monitor;
  (void) file;
  (void) other;
  if (event == G_FILE_MONITOR_EVENT_CHANGES_DONE_HINT || event == G_FILE_MONITOR_EVENT_CREATED ||
      event == G_FILE_MONITOR_EVENT_DELETED || event == G_FILE_MONITOR_EVENT_RENAMED ||
      event == G_FILE_MONITOR_EVENT_MOVED_IN || event == G_FILE_MONITOR_EVENT_MOVED_OUT)
    mesh_world_list_reload (MESH_WORLD_LIST (data), NULL);
}

gboolean
mesh_world_list_set_watching (MeshWorldList *list, gboolean enabled, GError **error)
{
  if (enabled && !list->monitor)
    {
      g_autoptr (GFile) dir = g_file_new_for_path (list->directory);
      g_autoptr (GFileMonitor) monitor = g_file_monitor_directory (dir, G_FILE_MONITOR_WATCH_MOVES, NULL, error);
      if (!monitor || !mesh_world_list_reload (list, error))
        return FALSE;
      list->monitor = g_steal_pointer (&monitor);
      g_signal_connect_object (list->monitor, "changed", G_CALLBACK (directory_changed), list, 0);
    }
  else if (!enabled && list->monitor)
    {
      g_file_monitor_cancel (list->monitor);
      g_clear_object (&list->monitor);
    }
  return TRUE;
}

MeshWorld *
mesh_world_list_install (MeshWorldList *list, const gchar *path, const gchar *name, GError **error)
{
  g_autoptr (MeshWorld) world = mesh_world_open (path, error);
  if (!world)
    return NULL;
  MeshWorld *installed = mesh_world_install (world, list->directory, name, error);
  if (installed)
    mesh_world_list_reload (list, NULL);
  return installed;
}

gboolean
mesh_world_list_delete (MeshWorldList *list, guint first, guint count, GError **error)
{
  const guint size = g_list_model_get_n_items (G_LIST_MODEL (list->model));
  if (first > size || count > size - first)
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT, "Invalid world selection");
      return FALSE;
    }
  gboolean ok = TRUE;
  for (guint i = 0; ok && i < count; ++i)
    {
      g_autoptr (MeshWorld) world = g_list_model_get_item (G_LIST_MODEL (list->model), first + i);
      ok = mesh_world_delete (world, error);
    }
  if (count)
    mesh_world_list_reload (list, NULL);
  return ok;
}

gboolean
mesh_world_list_reset_icon (MeshWorldList *list, guint index, GError **error)
{
  g_autoptr (MeshWorld) world = g_list_model_get_item (G_LIST_MODEL (list->model), index);
  if (!world)
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT, "Invalid world selection");
      return FALSE;
    }
  if (!mesh_world_reset_icon (world, error))
    return FALSE;
  g_list_model_items_changed (G_LIST_MODEL (list->model), index, 1, 1);
  return TRUE;
}

gboolean
mesh_world_list_import_files (MeshWorldList *list, GSList *files, GError **error)
{
  g_autoptr (GFile) target = g_file_new_for_path (list->directory);
  for (GSList *entry = files; entry; entry = entry->next)
    {
      GFile *file = entry->data;
      g_autofree gchar *path = g_file_get_path (file);
      g_autoptr (GFile) parent = g_file_get_parent (file);
      if (!path || (parent && g_file_equal (parent, target)))
        continue;
      g_autoptr (MeshWorld) installed = mesh_world_list_install (list, path, NULL, error);
      if (!installed)
        return FALSE;
    }
  return TRUE;
}

GStrv
mesh_world_list_export_uris (MeshWorldList *list, const guint *indices, guint count)
{
  g_autoptr (GPtrArray) uris = g_ptr_array_new_with_free_func (g_free);
  for (guint i = 0; i < count; ++i)
    {
      g_autoptr (MeshWorld) world = g_list_model_get_item (G_LIST_MODEL (list->model), indices[i]);
      if (world)
        {
          g_autoptr (GFile) file = g_file_new_for_path (mesh_world_path (world));
          g_ptr_array_add (uris, g_file_get_uri (file));
        }
    }
  g_ptr_array_add (uris, NULL);
  return (GStrv) g_ptr_array_free (g_steal_pointer (&uris), FALSE);
}
