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

#include "mesh-export-to-zip-task.h"

typedef struct
{
  gchar *directory;
  gchar *prefix;
  gchar **files;
  gchar **exclude;
  GHashTable *extras;
  MeshZipProgress progress;
  gpointer progress_data;
} ExportZip;

typedef struct
{
  GTask *task;
  gchar *name;
  guint done;
  guint total;
} ExportProgress;

static void
export_zip_free (gpointer data)
{
  ExportZip *job = data;
  g_free (job->directory);
  g_free (job->prefix);
  g_strfreev (job->files);
  g_strfreev (job->exclude);
  g_hash_table_unref (job->extras);
  g_free (job);
}

static void
export_progress_free (gpointer data)
{
  ExportProgress *event = data;
  g_object_unref (event->task);
  g_free (event->name);
  g_free (event);
}

static gboolean
emit_progress (gpointer data)
{
  const ExportProgress *event = data;
  const ExportZip *job = g_task_get_task_data (event->task);
  if (!g_task_get_completed (event->task))
    job->progress (event->name, event->done, event->total, job->progress_data);
  return G_SOURCE_REMOVE;
}

static void
report_progress (const gchar *name, guint done, guint total, gpointer data)
{
  GTask *task = data;
  ExportProgress *event = g_new (ExportProgress, 1);
  *event = (ExportProgress){ g_object_ref (task), g_strdup (name), done, total };
  g_autoptr (GSource) source = g_idle_source_new ();
  g_source_set_priority (source, G_PRIORITY_DEFAULT);
  g_source_set_callback (source, emit_progress, event, export_progress_free);
  g_source_attach (source, g_task_get_context (task));
}

static void
export_worker (GTask *task, gpointer source_object, gpointer task_data, GCancellable *cancellable)
{
  const ExportZip *job = task_data;
  g_autofree gchar *output = g_file_get_path (G_FILE (source_object));
  if (!output || !g_file_test (job->directory, G_FILE_TEST_IS_DIR))
    {
      g_task_return_new_error (task, G_IO_ERROR, G_IO_ERROR_NOT_DIRECTORY,
                               "Export needs a local output file and a source directory");
      return;
    }

  const guint count = job->files ? g_strv_length (job->files) : 0;
  const guint total = count + g_hash_table_size (job->extras);
  g_autofree MeshZipEntry *entries = g_new0 (MeshZipEntry, total);
  g_autoptr (GPtrArray) owned_strings = g_ptr_array_new_with_free_func (g_free);
  g_autoptr (GList) extras = g_hash_table_get_keys (job->extras);
  extras = g_list_sort (g_steal_pointer (&extras), (GCompareFunc) g_strcmp0);
  guint index = 0;
  for (GList *item = extras; item; item = item->next)
    {
      entries[index].name = item->data;
      entries[index++].contents = g_hash_table_lookup (job->extras, item->data);
    }

  for (guint i = 0; i < count; ++i)
    {
      const gchar *relative = job->files[i];
      if (job->exclude && g_strv_contains ((const gchar *const *) job->exclude, relative))
        {
          entries[index++].skip = TRUE;
          continue;
        }
      gchar *absolute = mesh_fs_path_inside (job->directory, relative);
      if (!absolute)
        {
          g_task_return_new_error (task, G_IO_ERROR, G_IO_ERROR_INVALID_FILENAME, "Invalid export path: %s", relative);
          return;
        }
      gchar *name = g_strconcat (job->prefix, relative, NULL);
      g_ptr_array_add (owned_strings, absolute);
      g_ptr_array_add (owned_strings, name);
      entries[index++] = (MeshZipEntry){ .name = name, .source = absolute };
    }

  g_autoptr (GError) error = NULL;
  if (mesh_zip_write (output, entries, total, cancellable, job->progress ? report_progress : NULL, task, &error))
    g_task_return_boolean (task, TRUE);
  else
    g_task_return_error (task, g_steal_pointer (&error));
}

void
mesh_export_zip_async (GFile *output, const gchar *directory, const gchar *const *files, const gchar *prefix, const gchar *const *exclude, GHashTable *extra_files, GCancellable *cancellable, MeshZipProgress progress, gpointer progress_data, GAsyncReadyCallback callback, gpointer user_data)
{
  g_autoptr (GTask) task = g_task_new (output, cancellable, callback, user_data);
  g_task_set_source_tag (task, mesh_export_zip_async);
  g_task_set_check_cancellable (task, FALSE);
  ExportZip *job = g_new0 (ExportZip, 1);
  job->directory = mesh_fs_absolute (directory);
  job->prefix = g_strdup (prefix ? prefix : "");
  job->files = g_strdupv ((gchar **) files);
  job->exclude = g_strdupv ((gchar **) exclude);
  job->extras = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, (GDestroyNotify) g_bytes_unref);
  job->progress = progress;
  job->progress_data = progress_data;
  if (extra_files)
    {
      GHashTableIter iterator;
      gpointer key, value;
      g_hash_table_iter_init (&iterator, extra_files);
      while (g_hash_table_iter_next (&iterator, &key, &value))
        g_hash_table_insert (job->extras, g_strdup (key), g_bytes_ref (value));
    }
  g_task_set_task_data (task, job, export_zip_free);
  g_task_run_in_thread (task, export_worker);
}

gboolean
mesh_export_zip_finish (GFile *output, GAsyncResult *result, GError **error)
{
  g_return_val_if_fail (g_task_is_valid (result, output), FALSE);
  return g_task_propagate_boolean (G_TASK (result), error);
}

gboolean
mesh_instance_export_write (const gchar *output, const gchar *root, const gchar *name, MeshPathFilter exclude, gpointer filter, const MeshZipEntry *icon, GError **error)
{
  const gchar *const metadata[] = { "instance.cfg", "mmc-pack.json" };
  for (guint i = 0; i < G_N_ELEMENTS (metadata); ++i)
    {
      g_autofree gchar *path = g_build_filename (root, metadata[i], NULL);
      gboolean exists = g_file_test (path, G_FILE_TEST_IS_REGULAR);
      if ((!exists && i == 0) || (exists && exclude && exclude (metadata[i], filter)))
        {
          g_set_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "The instance archive needs %s", metadata[i]);
          return FALSE;
        }
    }
  return mesh_zip_compress_directory_with_files (output, root, name, exclude, filter, icon, icon ? 1 : 0, error);
}
