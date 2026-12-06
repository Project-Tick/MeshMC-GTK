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

#include "mesh-recursive-file-system-watcher.h"

struct _MeshFileWatcher
{
  GObject parent_instance;
  GFile *root;
  GHashTable *monitors;
  GPtrArray *files;
  MeshPathFilter match;
  gpointer match_data;
  GDestroyNotify match_destroy;
  gboolean enabled;
  gboolean watch_files;
};

G_DEFINE_TYPE (MeshFileWatcher, mesh_file_watcher, G_TYPE_OBJECT)

enum
{
  FILES_CHANGED,
  FILE_CHANGED,
  SIGNAL_COUNT
};

static guint signals[SIGNAL_COUNT];

static void
cancel_monitor (gpointer value)
{
  g_file_monitor_cancel (value);
  g_object_unref (value);
}

static void
mesh_file_watcher_finalize (GObject *object)
{
  MeshFileWatcher *watcher = MESH_FILE_WATCHER (object);
  g_hash_table_unref (watcher->monitors);
  g_ptr_array_unref (watcher->files);
  g_clear_object (&watcher->root);
  if (watcher->match_destroy)
    watcher->match_destroy (watcher->match_data);
  G_OBJECT_CLASS (mesh_file_watcher_parent_class)->finalize (object);
}

static void
mesh_file_watcher_class_init (MeshFileWatcherClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = mesh_file_watcher_finalize;
  signals[FILES_CHANGED] = g_signal_new ("files-changed", G_TYPE_FROM_CLASS (klass), G_SIGNAL_RUN_LAST,
                                         0, NULL, NULL, NULL, G_TYPE_NONE, 0);
  signals[FILE_CHANGED] = g_signal_new ("file-changed", G_TYPE_FROM_CLASS (klass), G_SIGNAL_RUN_LAST,
                                        0, NULL, NULL, NULL, G_TYPE_NONE, 1, G_TYPE_STRING);
}

static void
mesh_file_watcher_init (MeshFileWatcher *watcher)
{
  watcher->monitors = g_hash_table_new_full (g_file_hash, (GEqualFunc) g_file_equal, g_object_unref, cancel_monitor);
  watcher->files = g_ptr_array_new_with_free_func (g_free);
}

MeshFileWatcher *
mesh_file_watcher_new (void)
{
  return g_object_new (MESH_TYPE_FILE_WATCHER, NULL);
}

static void refresh (MeshFileWatcher *watcher);

static void
on_changed (GFileMonitor *monitor, GFile *file, GFile *other, GFileMonitorEvent event, MeshFileWatcher *watcher)
{
  (void) monitor;
  (void) other;
  if (!watcher->enabled)
    return;

  switch (event)
    {
    case G_FILE_MONITOR_EVENT_CHANGED:
    case G_FILE_MONITOR_EVENT_CHANGES_DONE_HINT:
    case G_FILE_MONITOR_EVENT_ATTRIBUTE_CHANGED:
      if (watcher->watch_files &&
          g_file_query_file_type (file, G_FILE_QUERY_INFO_NOFOLLOW_SYMLINKS, NULL) != G_FILE_TYPE_DIRECTORY)
        {
          g_autofree gchar *path = g_file_get_parse_name (file);
          g_signal_emit (watcher, signals[FILE_CHANGED], 0, path);
        }
      break;
    default:
      refresh (watcher);
      break;
    }
}

static gint
compare_files (gconstpointer a, gconstpointer b)
{
  const GFileInfo *left = *(GFileInfo *const *) a;
  const GFileInfo *right = *(GFileInfo *const *) b;
  const gboolean left_dir = g_file_info_get_file_type ((GFileInfo *) left) == G_FILE_TYPE_DIRECTORY;
  const gboolean right_dir = g_file_info_get_file_type ((GFileInfo *) right) == G_FILE_TYPE_DIRECTORY;
  if (left_dir != right_dir)
    return left_dir ? -1 : 1;
  return g_strcmp0 (g_file_info_get_name ((GFileInfo *) left), g_file_info_get_name ((GFileInfo *) right));
}

static void
scan (MeshFileWatcher *watcher, GFile *directory, GPtrArray *files, GHashTable *seen)
{
  g_autoptr (GFileEnumerator) enumerator =
      g_file_enumerate_children (directory, "standard::name,standard::type,standard::is-symlink",
                                 G_FILE_QUERY_INFO_NONE, NULL, NULL);
  if (!enumerator)
    return;

  if (watcher->enabled)
    {
      g_hash_table_add (seen, g_object_ref (directory));
      if (!g_hash_table_contains (watcher->monitors, directory))
        {
          GFileMonitor *monitor = g_file_monitor_directory (directory, G_FILE_MONITOR_WATCH_MOVES, NULL, NULL);
          if (monitor)
            {
              g_signal_connect_object (monitor, "changed", G_CALLBACK (on_changed), watcher, G_CONNECT_DEFAULT);
              g_hash_table_insert (watcher->monitors, g_object_ref (directory), monitor);
            }
        }
    }

  g_autoptr (GPtrArray) entries = g_ptr_array_new_with_free_func (g_object_unref);
  GFileInfo *info;
  while ((info = g_file_enumerator_next_file (enumerator, NULL, NULL)))
    g_ptr_array_add (entries, info);
  g_ptr_array_sort (entries, compare_files);

  for (guint i = 0; i < entries->len; ++i)
    {
      info = g_ptr_array_index (entries, i);
      g_autoptr (GFile) child = g_file_get_child (directory, g_file_info_get_name (info));
      const GFileType type = g_file_info_get_file_type (info);
      if (type == G_FILE_TYPE_DIRECTORY && !g_file_info_get_is_symlink (info))
        scan (watcher, child, files, seen);
      else if (type == G_FILE_TYPE_REGULAR && watcher->match)
        {
          g_autofree gchar *relative = g_file_get_relative_path (watcher->root, child);
          if (watcher->match (relative, watcher->match_data))
            g_ptr_array_add (files, g_steal_pointer (&relative));
        }
    }
}

static gboolean
remove_unseen (gpointer file, gpointer monitor, gpointer data)
{
  (void) monitor;
  return !g_hash_table_contains (data, file);
}

static gboolean
files_equal (GPtrArray *left, GPtrArray *right)
{
  if (left->len != right->len)
    return FALSE;
  for (guint i = 0; i < left->len; ++i)
    if (!g_str_equal (g_ptr_array_index (left, i), g_ptr_array_index (right, i)))
      return FALSE;
  return TRUE;
}

static void
refresh (MeshFileWatcher *watcher)
{
  g_autoptr (GHashTable) seen = g_hash_table_new_full (g_file_hash, (GEqualFunc) g_file_equal, g_object_unref, NULL);
  g_autoptr (GPtrArray) files = g_ptr_array_new_with_free_func (g_free);
  if (watcher->root)
    scan (watcher, watcher->root, files, seen);
  g_hash_table_foreach_remove (watcher->monitors, remove_unseen, seen);
  if (!files_equal (watcher->files, files))
    {
      g_ptr_array_unref (watcher->files);
      watcher->files = g_steal_pointer (&files);
      g_signal_emit (watcher, signals[FILES_CHANGED], 0);
    }
}

void
mesh_file_watcher_set_root (MeshFileWatcher *watcher, GFile *root)
{
  if (g_set_object (&watcher->root, root))
    refresh (watcher);
}

GFile *
mesh_file_watcher_get_root (MeshFileWatcher *watcher)
{
  return watcher->root;
}

void
mesh_file_watcher_set_watch_files (MeshFileWatcher *watcher, gboolean watch_files)
{
  watcher->watch_files = watch_files;
}

void
mesh_file_watcher_set_filter (MeshFileWatcher *watcher, MeshPathFilter match, gpointer data, GDestroyNotify destroy)
{
  if (watcher->match_destroy)
    watcher->match_destroy (watcher->match_data);
  watcher->match = match;
  watcher->match_data = data;
  watcher->match_destroy = destroy;
  refresh (watcher);
}

GPtrArray *
mesh_file_watcher_get_files (MeshFileWatcher *watcher)
{
  return watcher->files;
}

void
mesh_file_watcher_set_enabled (MeshFileWatcher *watcher, gboolean enabled)
{
  if (watcher->enabled == enabled)
    return;
  watcher->enabled = enabled;
  if (enabled)
    refresh (watcher);
  else
    g_hash_table_remove_all (watcher->monitors);
}
