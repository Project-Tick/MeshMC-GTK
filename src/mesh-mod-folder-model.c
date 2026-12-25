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

#include "mesh-mod-folder-model.h"

#include "mesh-file-system.h"
#include "mesh-mod-folder-load-task.h"
#include "mesh-pack-layout.h"

struct _MeshModFolder
{
  GObject parent_instance;
  gchar *path;
  GListStore *store;
  GFileMonitor *monitor;
  MeshModMetadataIndex *metadata;
  MeshModFolderKind kind;
  gboolean read_only;
  guint64 reload_serial;
};

G_DEFINE_FINAL_TYPE (MeshModFolder, mesh_mod_folder, G_TYPE_OBJECT)

static void
finalize (GObject *object)
{
  MeshModFolder *folder = MESH_MOD_FOLDER (object);
  if (folder->monitor)
    g_file_monitor_cancel (folder->monitor);
  g_clear_object (&folder->monitor);
  g_clear_object (&folder->store);
  g_clear_object (&folder->metadata);
  g_free (folder->path);
  G_OBJECT_CLASS (mesh_mod_folder_parent_class)->finalize (object);
}

static void
mesh_mod_folder_class_init (MeshModFolderClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = finalize;
}

static void
mesh_mod_folder_init (MeshModFolder *folder)
{
  folder->store = g_list_store_new (MESH_TYPE_MOD);
}

MeshModFolder *
mesh_mod_folder_new (const gchar *directory, MeshModFolderKind kind)
{
  MeshModFolder *folder = g_object_new (MESH_TYPE_MOD_FOLDER, NULL);
  folder->path = mesh_fs_absolute (directory);
  folder->kind = kind;
  folder->metadata = mesh_mod_metadata_index_new (folder->path);
  return folder;
}

const gchar *
mesh_mod_folder_directory (MeshModFolder *folder)
{
  return folder->path;
}

GListModel *
mesh_mod_folder_model (MeshModFolder *folder)
{
  return G_LIST_MODEL (folder->store);
}

MeshModMetadataIndex *
mesh_mod_folder_metadata (MeshModFolder *folder)
{
  return folder->metadata;
}

static void
replace_rows (MeshModFolder *folder, GPtrArray *mods)
{
  g_list_store_splice (folder->store, 0, g_list_model_get_n_items (mesh_mod_folder_model (folder)), mods->pdata, mods->len);
}

static GPtrArray *
scan (MeshModFolder *folder, GCancellable *cancellable, GError **error)
{
  if (!mesh_mod_metadata_index_load (folder->metadata, error))
    return NULL;
  g_autoptr (GError) read_error = NULL;
  GPtrArray *mods = mesh_mod_folder_load (folder->path, folder->kind == MESH_MOD_FOLDER_MODS, cancellable, &read_error);
  if (mods)
    return mods;
  if (g_error_matches (read_error, G_IO_ERROR, G_IO_ERROR_NOT_FOUND))
    return g_ptr_array_new_with_free_func (g_object_unref);
  g_propagate_error (error, g_steal_pointer (&read_error));
  return NULL;
}

gboolean
mesh_mod_folder_reload (MeshModFolder *folder, GError **error)
{
  ++folder->reload_serial;
  g_autoptr (GPtrArray) mods = scan (folder, NULL, error);
  if (!mods)
    return FALSE;
  replace_rows (folder, mods);
  return TRUE;
}

static void
reload_worker (GTask *task, gpointer source, gpointer data, GCancellable *cancellable)
{
  (void) data;
  g_autoptr (GError) error = NULL;
  GPtrArray *mods = scan (MESH_MOD_FOLDER (source), cancellable, &error);
  if (mods)
    g_task_return_pointer (task, mods, (GDestroyNotify) g_ptr_array_unref);
  else
    g_task_return_error (task, g_steal_pointer (&error));
}

void
mesh_mod_folder_reload_async (MeshModFolder *folder, GCancellable *cancellable, GAsyncReadyCallback callback, gpointer data)
{
  g_autoptr (GTask) task = g_task_new (folder, cancellable, callback, data);
  g_task_set_source_tag (task, mesh_mod_folder_reload_async);
  guint64 *serial = g_new (guint64, 1);
  *serial = ++folder->reload_serial;
  g_task_set_task_data (task, serial, g_free);
  g_task_run_in_thread (task, reload_worker);
}

gboolean
mesh_mod_folder_reload_finish (MeshModFolder *folder, GAsyncResult *result, GError **error)
{
  g_return_val_if_fail (g_task_is_valid (result, folder), FALSE);
  GTask *task = G_TASK (result);
  g_autoptr (GPtrArray) mods = g_task_propagate_pointer (task, error);
  if (!mods)
    return FALSE;
  const guint64 *serial = g_task_get_task_data (task);
  if (*serial == folder->reload_serial)
    replace_rows (folder, mods);
  return TRUE;
}

static void
monitor_done (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) data;
  mesh_mod_folder_reload_finish (MESH_MOD_FOLDER (source), result, NULL);
}

static void
directory_changed (GFileMonitor *monitor, GFile *file, GFile *other, GFileMonitorEvent event, gpointer data)
{
  (void) monitor;
  (void) file;
  (void) other;
  if (event == G_FILE_MONITOR_EVENT_CHANGES_DONE_HINT || event == G_FILE_MONITOR_EVENT_DELETED ||
      event == G_FILE_MONITOR_EVENT_RENAMED || event == G_FILE_MONITOR_EVENT_MOVED_IN || event == G_FILE_MONITOR_EVENT_MOVED_OUT)
    mesh_mod_folder_reload_async (MESH_MOD_FOLDER (data), NULL, monitor_done, NULL);
}

gboolean
mesh_mod_folder_watch (MeshModFolder *folder, gboolean enabled, GError **error)
{
  if (!enabled)
    {
      if (folder->monitor)
        g_file_monitor_cancel (folder->monitor);
      g_clear_object (&folder->monitor);
      return TRUE;
    }
  if (folder->monitor)
    return TRUE;
  if (!mesh_fs_ensure_directory (folder->path, error))
    return FALSE;
  g_autoptr (GFile) path = g_file_new_for_path (folder->path);
  g_autoptr (GFileMonitor) monitor = g_file_monitor_directory (path, G_FILE_MONITOR_WATCH_MOVES, NULL, error);
  if (!monitor)
    return FALSE;
  folder->monitor = g_steal_pointer (&monitor);
  g_signal_connect_object (folder->monitor, "changed", G_CALLBACK (directory_changed), folder, 0);
  return TRUE;
}

void
mesh_mod_folder_set_read_only (MeshModFolder *folder, gboolean read_only)
{
  folder->read_only = read_only;
}

gboolean
mesh_mod_folder_is_read_only (MeshModFolder *folder)
{
  return folder->read_only;
}

static gboolean
writable (MeshModFolder *folder, GError **error)
{
  if (!folder->read_only)
    return TRUE;
  g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_PERMISSION_DENIED, "Mod folder is read-only during this operation");
  return FALSE;
}

static gboolean
accepts (MeshModFolder *folder, MeshMod *mod)
{
  if (folder->kind == MESH_MOD_FOLDER_DATAPACKS)
    return (mesh_mod_kind (mod) == MESH_MOD_ZIP || mesh_mod_kind (mod) == MESH_MOD_DIRECTORY) &&
           mesh_pack_layout_is_datapack (mesh_mod_path (mod));
  if (folder->kind == MESH_MOD_FOLDER_SHADERS)
    return mesh_pack_layout_is_shader (mesh_mod_path (mod));
  return TRUE;
}

static gboolean
copy_regular (const gchar *source, const gchar *path, GChecksum *checksum, gint64 *size, GError **error)
{
  g_autoptr (GFile) src = g_file_new_for_path (source);
  g_autoptr (GFile) dst = g_file_new_for_path (path);
  if (g_file_equal (src, dst))
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_EXISTS, "This mod is already installed here");
      return FALSE;
    }
  g_autoptr (GFileInputStream) in = g_file_read (src, NULL, error);
  if (!in)
    return FALSE;
  g_autoptr (GFileOutputStream) out = g_file_replace (dst, NULL, FALSE, G_FILE_CREATE_REPLACE_DESTINATION, NULL, error);
  if (!out)
    return FALSE;
  guint8 bytes[64 * 1024];
  gssize count;
  while ((count = g_input_stream_read (G_INPUT_STREAM (in), bytes, sizeof bytes, NULL, error)) > 0)
    {
      if (!g_output_stream_write_all (G_OUTPUT_STREAM (out), bytes, count, NULL, NULL, error))
        break;
      g_checksum_update (checksum, bytes, count);
      *size += count;
    }
  if (count != 0)
    {
      g_autoptr (GCancellable) cancel = g_cancellable_new ();
      g_cancellable_cancel (cancel);
      g_output_stream_close (G_OUTPUT_STREAM (out), cancel, NULL);
      return FALSE;
    }
  return g_output_stream_close (G_OUTPUT_STREAM (out), NULL, error);
}

static gboolean
install_file (MeshModFolder *folder, const gchar *path, GError **error)
{
  if (!writable (folder, error))
    return FALSE;
  g_autoptr (MeshMod) mod = mesh_mod_open (path, error);
  if (!mod)
    return FALSE;
  if (!accepts (folder, mod))
    {
      g_set_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "Unsupported pack layout: %s", path);
      return FALSE;
    }
  if (!mesh_fs_ensure_directory (folder->path, error))
    return FALSE;
  g_autofree gchar *target = g_build_filename (folder->path, mesh_mod_id (mod), NULL);
  if (mesh_mod_kind (mod) == MESH_MOD_DIRECTORY)
    {
      if (g_file_test (target, G_FILE_TEST_EXISTS | G_FILE_TEST_IS_SYMLINK))
        {
          g_set_error (error, G_IO_ERROR, G_IO_ERROR_EXISTS, "Mod folder already exists: %s", target);
          return FALSE;
        }
      if (!mesh_fs_copy (mesh_mod_path (mod), target, FALSE, NULL, NULL, error))
        {
          mesh_fs_remove (target, NULL);
          return FALSE;
        }
    }
  else
    {
      if (mesh_mod_enabled (mod) && !g_file_test (target, G_FILE_TEST_EXISTS))
        {
          g_autofree gchar *disabled = g_strconcat (target, ".disabled", NULL);
          if (g_file_test (disabled, G_FILE_TEST_IS_REGULAR))
            g_set_str (&target, disabled);
        }
      g_autoptr (GChecksum) checksum = g_checksum_new (G_CHECKSUM_SHA1);
      gint64 size = 0;
      if (!copy_regular (mesh_mod_path (mod), target, checksum, &size, error))
        return FALSE;
      g_autofree gchar *basename = g_path_get_basename (target);
      MeshModOrigin origin = {
        .filename = basename,
        .platform = "local",
        .name = (gchar *) mesh_mod_name (mod),
        .sha1 = (gchar *) g_checksum_get_string (checksum),
        .file_size = size,
      };
      if (!mesh_mod_metadata_index_put (folder->metadata, &origin, error))
        {
          mesh_mod_folder_reload_async (folder, NULL, monitor_done, NULL);
          return FALSE;
        }
    }
  return TRUE;
}

gboolean
mesh_mod_folder_install (MeshModFolder *folder, const gchar *path, GError **error)
{
  if (!install_file (folder, path, error))
    return FALSE;
  mesh_mod_folder_reload_async (folder, NULL, monitor_done, NULL);
  return TRUE;
}

static MeshMod *
get_mod (MeshModFolder *folder, guint position, GError **error)
{
  if (!writable (folder, error))
    return NULL;
  MeshMod *mod = g_list_model_get_item (mesh_mod_folder_model (folder), position);
  if (!mod)
    g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT, "Invalid mod selection");
  return mod;
}

gboolean
mesh_mod_folder_set_enabled (MeshModFolder *folder, guint position, gboolean enabled, GError **error)
{
  g_autoptr (MeshMod) mod = get_mod (folder, position, error);
  if (!mod || !mesh_mod_set_enabled (mod, enabled, error))
    return FALSE;
  g_list_model_items_changed (mesh_mod_folder_model (folder), position, 1, 1);
  return TRUE;
}

gboolean
mesh_mod_folder_delete (MeshModFolder *folder, guint position, GError **error)
{
  g_autoptr (MeshMod) mod = get_mod (folder, position, error);
  if (!mod || !mesh_mod_delete (mod, error))
    return FALSE;
  gboolean ok = mesh_mod_metadata_index_remove (folder->metadata, mesh_mod_id (mod), error);
  g_list_store_remove (folder->store, position);
  return ok;
}

gboolean
mesh_mod_folder_import_files (MeshModFolder *folder, GSList *files, GError **error)
{
  for (GSList *item = files; item; item = item->next)
    {
      g_autofree gchar *path = g_file_get_path (item->data);
      if (path && !install_file (folder, path, error))
        return FALSE;
    }
  mesh_mod_folder_reload_async (folder, NULL, monitor_done, NULL);
  return TRUE;
}
