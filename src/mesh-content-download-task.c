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

#include "mesh-content-download-task.h"

#include <errno.h>
#include <glib/gstdio.h>

#include "mesh-download.h"
#include "mesh-file-system.h"
#include "mesh-i18n.h"
#include "mesh-json-format.h"
#include "mesh-net-job.h"

typedef struct
{
  const MeshDownloadItem *item;
  GFile *target;
  GFile *previous;
  GFile *staged;
  gchar *previous_etag;
} Transfer;

typedef struct _MeshContentDownloadTask
{
  MeshTask parent_instance;
  SoupSession *session;
  MeshModFolder *folder;
  GPtrArray *items;
  GPtrArray *transfers;
  GHashTable *local_files;
  gchar *stage;
  GError *install_error;
  guint completed;
  guint total;
  gboolean retain_stage;
} MeshContentDownloadTask;

typedef MeshTaskClass MeshContentDownloadTaskClass;

#define MESH_TYPE_CONTENT_DOWNLOAD_TASK (mesh_content_download_task_get_type ())
GType mesh_content_download_task_get_type (void);
G_DEFINE_FINAL_TYPE (MeshContentDownloadTask, mesh_content_download_task, MESH_TYPE_TASK)

static gboolean
nonempty (const gchar *text)
{
  return text && *text;
}

static void
transfer_free (gpointer data)
{
  Transfer *transfer = data;
  g_clear_object (&transfer->target);
  g_clear_object (&transfer->previous);
  g_clear_object (&transfer->staged);
  g_free (transfer->previous_etag);
  g_free (transfer);
}

static void
clear_run (MeshContentDownloadTask *self)
{
  if (self->stage && !self->retain_stage)
    {
      g_autoptr (GError) error = NULL;
      if (!mesh_fs_remove (self->stage, &error))
        mesh_task_add_warning (MESH_TASK (self), error->message);
    }
  g_clear_pointer (&self->stage, g_free);
  g_clear_pointer (&self->transfers, g_ptr_array_unref);
  g_clear_error (&self->install_error);
  self->retain_stage = FALSE;
  self->completed = 0;
  self->total = 0;
}

static void
mesh_content_download_task_finalize (GObject *object)
{
  MeshContentDownloadTask *self = (MeshContentDownloadTask *) object;
  clear_run (self);
  g_ptr_array_unref (self->items);
  g_clear_pointer (&self->local_files, g_hash_table_unref);
  g_clear_object (&self->folder);
  g_clear_object (&self->session);
  G_OBJECT_CLASS (mesh_content_download_task_parent_class)->finalize (object);
}

static gboolean
validate_item (const MeshDownloadItem *item, GError **error)
{
  const MeshModOrigin *origin = item->origin;
  if (!mesh_meta_valid_segment (origin->filename) || g_str_has_suffix (origin->filename, ".disabled") ||
      (nonempty (item->replaces_filename) && (!mesh_meta_valid_segment (item->replaces_filename) ||
                                              g_str_has_suffix (item->replaces_filename, ".disabled"))))
    {
      g_set_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_FILENAME, "Invalid download file name: %s",
                   origin->filename ? origin->filename : "");
      return FALSE;
    }
  if (nonempty (origin->sha1) && (strlen (origin->sha1) != 40 || strspn (origin->sha1, "0123456789abcdefABCDEF") != 40))
    {
      g_set_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "Invalid SHA-1 for %s", origin->filename);
      return FALSE;
    }
  return TRUE;
}

static gboolean
exists (GFile *file, GFileType *type, GError **error)
{
  g_autoptr (GError) failure = NULL;
  g_autoptr (GFileInfo) info = g_file_query_info (file, G_FILE_ATTRIBUTE_STANDARD_TYPE,
                                                  G_FILE_QUERY_INFO_NOFOLLOW_SYMLINKS, NULL, &failure);
  if (info)
    {
      *type = g_file_info_get_file_type (info);
      return TRUE;
    }
  *type = G_FILE_TYPE_UNKNOWN;
  if (g_error_matches (failure, G_IO_ERROR, G_IO_ERROR_NOT_FOUND))
    return TRUE;
  g_propagate_error (error, g_steal_pointer (&failure));
  return FALSE;
}

static GFileInfo *
previous_info (GFile *file, GError **error)
{
  return g_file_query_info (file, "standard::type,etag::value", G_FILE_QUERY_INFO_NOFOLLOW_SYMLINKS, NULL, error);
}

static gboolean
match_download (GFile *file, const MeshModOrigin *origin, GCancellable *cancel)
{
  if (!nonempty (origin->sha1))
    return FALSE;
  g_autoptr (GFileInputStream) stream = g_file_read (file, cancel, NULL);
  if (!stream)
    return FALSE;
  g_autoptr (GChecksum) checksum = g_checksum_new (G_CHECKSUM_SHA1);
  guint8 buffer[64 * 1024];
  gssize length;
  guint64 size = 0;
  while ((length = g_input_stream_read (G_INPUT_STREAM (stream), buffer, sizeof buffer, cancel, NULL)) > 0)
    {
      size += length;
      if (origin->file_size > 0 && size > (guint64) origin->file_size)
        return FALSE;
      g_checksum_update (checksum, buffer, length);
    }
  return length == 0 && (origin->file_size <= 0 || size == (guint64) origin->file_size) &&
         g_ascii_strcasecmp (g_checksum_get_string (checksum), origin->sha1) == 0;
}

static gchar *
filename_key (const gchar *filename)
{
#ifdef __APPLE__
  return g_utf8_casefold (filename, -1);
#else
  return g_strdup (filename);
#endif
}

static gboolean
same_file (GFile *a, GFile *b)
{
  g_autofree gchar *a_name = g_file_get_basename (a);
  g_autofree gchar *b_name = g_file_get_basename (b);
  g_autofree gchar *a_key = filename_key (a_name);
  g_autofree gchar *b_key = filename_key (b_name);
  return g_str_equal (a_key, b_key);
}

static gboolean
find_paths (Transfer *transfer, GFile *folder, GError **error)
{
  const MeshDownloadItem *item = transfer->item;
  const gchar *filename = item->origin->filename;
  const gchar *old_name = nonempty (item->replaces_filename) ? item->replaces_filename : filename;
  g_autoptr (GFile) old_file = g_file_get_child (folder, old_name);
  g_autofree gchar *disabled_name = g_strconcat (old_name, ".disabled", NULL);
  g_autoptr (GFile) disabled = g_file_get_child (folder, disabled_name);
  GFileType active_type, disabled_type;
  if (!exists (old_file, &active_type, error) || !exists (disabled, &disabled_type, error))
    return FALSE;
  if (active_type != G_FILE_TYPE_UNKNOWN && disabled_type != G_FILE_TYPE_UNKNOWN)
    {
      g_set_error (error, G_IO_ERROR, G_IO_ERROR_EXISTS, "Both enabled and disabled files exist for %s", old_name);
      return FALSE;
    }

  const gboolean was_disabled = disabled_type != G_FILE_TYPE_UNKNOWN;
  g_autofree gchar *target_name = was_disabled ? g_strconcat (filename, ".disabled", NULL) : g_strdup (filename);
  transfer->target = g_file_get_child (folder, target_name);
  const GFileType previous_type = was_disabled ? disabled_type : active_type;
  if (previous_type != G_FILE_TYPE_UNKNOWN)
    {
      if (previous_type != G_FILE_TYPE_REGULAR)
        {
          g_set_error (error, G_IO_ERROR, G_IO_ERROR_NOT_REGULAR_FILE, "Cannot replace %s: expected a regular file", old_name);
          return FALSE;
        }
      transfer->previous = g_object_ref (was_disabled ? disabled : old_file);
      g_autoptr (GFileInfo) info = previous_info (transfer->previous, error);
      if (!info)
        return FALSE;
      transfer->previous_etag = g_strdup (g_file_info_get_etag (info));
    }
  if (!transfer->previous || !same_file (transfer->previous, transfer->target))
    {
      GFileType target_type;
      if (!exists (transfer->target, &target_type, error))
        return FALSE;
      if (target_type != G_FILE_TYPE_UNKNOWN)
        {
          g_set_error (error, G_IO_ERROR, G_IO_ERROR_EXISTS, "Another file occupies %s", target_name);
          return FALSE;
        }
      g_autofree gchar *other_name = was_disabled ? g_strdup (filename) : g_strconcat (filename, ".disabled", NULL);
      g_autoptr (GFile) other = g_file_get_child (folder, other_name);
      if (!exists (other, &target_type, error))
        return FALSE;
      if (target_type != G_FILE_TYPE_UNKNOWN)
        {
          g_set_error (error, G_IO_ERROR, G_IO_ERROR_EXISTS, "Another file occupies %s", other_name);
          return FALSE;
        }
    }
  return TRUE;
}

static gboolean
record_install (MeshContentDownloadTask *self, const Transfer *transfer, GError **error)
{
  g_autoptr (MeshModOrigin) origin = mesh_mod_origin_copy (transfer->item->origin);
  if (nonempty (origin->sha1))
    {
      gchar *lower = g_ascii_strdown (origin->sha1, -1);
      g_free (origin->sha1);
      origin->sha1 = lower;
    }
  g_clear_pointer (&origin->installed_at, g_date_time_unref);
  origin->installed_at = g_date_time_new_now_utc ();
  MeshModMetadataIndex *index = mesh_mod_folder_metadata (self->folder);
  return mesh_mod_metadata_index_put (index, origin, error);
}

static void
remove_old_sidecar (MeshContentDownloadTask *self, const Transfer *transfer)
{
  if (!nonempty (transfer->item->replaces_filename))
    return;
  g_autofree gchar *from = filename_key (transfer->item->replaces_filename);
  g_autofree gchar *to = filename_key (transfer->item->origin->filename);
  g_autoptr (GError) warning = NULL;
  if (!g_str_equal (from, to) &&
      !mesh_mod_metadata_index_remove (mesh_mod_folder_metadata (self->folder), transfer->item->replaces_filename, &warning))
    mesh_task_add_warning (MESH_TASK (self), warning->message);
}

static gboolean
commit (MeshContentDownloadTask *self, Transfer *transfer, GError **error)
{
  if (mesh_mod_folder_is_read_only (self->folder))
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_PERMISSION_DENIED, "Mod folder is read-only");
      return FALSE;
    }
  g_autoptr (GFile) backup = NULL;
  const GFileCopyFlags flags = G_FILE_COPY_NO_FALLBACK_FOR_MOVE | G_FILE_COPY_NOFOLLOW_SYMLINKS;
  if (transfer->previous)
    {
      g_autoptr (GFileInfo) info = previous_info (transfer->previous, error);
      if (!info)
        return FALSE;
      if (g_file_info_get_file_type (info) != G_FILE_TYPE_REGULAR ||
          g_strcmp0 (transfer->previous_etag, g_file_info_get_etag (info)) != 0)
        {
          g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_BUSY, "The file to replace changed during download");
          return FALSE;
        }
      g_autofree gchar *stage_path = g_file_get_path (transfer->staged);
      g_autofree gchar *backup_path = g_strconcat (stage_path, ".previous", NULL);
      backup = g_file_new_for_path (backup_path);
      if (!g_file_move (transfer->previous, backup, flags, NULL, NULL, NULL, error))
        return FALSE;
    }

  if (g_file_move (transfer->staged, transfer->target, flags, NULL, NULL, NULL, error))
    {
      if (record_install (self, transfer, error))
        {
          if (backup)
            g_file_delete (backup, NULL, NULL);
          remove_old_sidecar (self, transfer);
          return TRUE;
        }
      g_autoptr (GError) failure = NULL;
      if (!g_file_move (transfer->target, transfer->staged, flags, NULL, NULL, NULL, &failure))
        mesh_task_add_warning (MESH_TASK (self), failure->message);
    }
  g_autoptr (GError) failure = NULL;
  if (backup && !g_file_move (backup, transfer->previous, flags, NULL, NULL, NULL, &failure))
    {
      self->retain_stage = TRUE;
      g_autofree gchar *path = g_file_get_path (backup);
      g_autofree gchar *warning = g_strdup_printf ("Previous file retained at %s (%s)", path, failure->message);
      mesh_task_add_warning (MESH_TASK (self), warning);
    }
  return FALSE;
}

static void
folder_reloaded (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) data;
  mesh_mod_folder_reload_finish (MESH_MOD_FOLDER (source), result, NULL);
}

static void
finish_run (MeshContentDownloadTask *self, const GError *error)
{
  MeshTask *task = MESH_TASK (self);
  g_autoptr (GError) result = error ? g_error_copy (error) : NULL;
  if (self->completed)
    mesh_mod_folder_reload_async (self->folder, NULL, folder_reloaded, NULL);
  clear_run (self);
  g_object_set_data (G_OBJECT (self->folder), "mesh-content-download", NULL);
  if (g_cancellable_is_cancelled (mesh_task_cancellable (task)))
    mesh_task_aborted (task);
  else if (result)
    mesh_task_fail (task, result);
  else
    mesh_task_succeed (task);
}

static void
progress (guint index, MeshNetPartState state, guint attempt, guint64 received, gint64 total, gpointer data)
{
  (void) attempt;
  (void) received;
  (void) total;
  MeshContentDownloadTask *self = data;
  MeshTask *task = MESH_TASK (self);
  if (state != MESH_NET_PART_SUCCEEDED || g_cancellable_is_cancelled (mesh_task_cancellable (task)))
    return;
  g_autoptr (GError) error = NULL;
  if (commit (self, self->transfers->pdata[index], &error))
    ++self->completed;
  else if (!self->install_error)
    self->install_error = g_steal_pointer (&error);
  else
    mesh_task_add_warning (task, error->message);
  g_autofree gchar *details = mesh_net_file_count_details (self->completed, self->total);
  mesh_task_set_details (task, details);
  mesh_task_set_progress (task, self->completed, self->total);
}

static void
downloaded (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) source;
  g_autoptr (MeshTask) task = data;
  MeshContentDownloadTask *self = (MeshContentDownloadTask *) task;
  g_autoptr (GError) error = NULL;
  g_autoptr (GPtrArray) responses = mesh_net_job_run_finish (result, NULL, &error);
  finish_run (self, self->install_error ? self->install_error : error);
}

static gboolean
already_installed (MeshContentDownloadTask *self, Transfer *transfer)
{
  return !transfer->item->replace_existing && transfer->previous && same_file (transfer->previous, transfer->target) &&
         match_download (transfer->previous, transfer->item->origin, mesh_task_cancellable (MESH_TASK (self)));
}

static gboolean
queue_transfer (MeshContentDownloadTask *self, Transfer *transfer, GPtrArray *actions, GError **error)
{
  const MeshModOrigin *origin = transfer->item->origin;
  if (transfer->previous && !transfer->item->replace_existing)
    {
      g_set_error (error, G_IO_ERROR, G_IO_ERROR_EXISTS, "A different file named %s is already installed", origin->filename);
      return FALSE;
    }
  if (transfer->item->browser_download_only || !nonempty (origin->download_url))
    {
      g_set_error (error, G_IO_ERROR, G_IO_ERROR_NOT_SUPPORTED, "Download %s manually in your browser", origin->filename);
      return FALSE;
    }
  g_autofree gchar *number = g_strdup_printf ("%u", actions->len);
  g_autofree gchar *path = g_build_filename (self->stage, number, NULL);
  transfer->staged = g_file_new_for_path (path);
  const MeshDownloadOptions options = {
    .uri = origin->download_url,
    .destination = path,
    .flags = MESH_DOWNLOAD_NO_MIRRORS,
    .validation = {
        .has_maximum_size = origin->file_size > 0,
        .require_exact_size = origin->file_size > 0,
        .maximum_size = origin->file_size > 0 ? (guint64) origin->file_size : 0,
        .algorithm = G_CHECKSUM_SHA1,
        .expected_digest = nonempty (origin->sha1) ? origin->sha1 : NULL,
    },
  };
  g_ptr_array_add (actions, mesh_download_new (self->session, &options));
  return TRUE;
}

static gboolean
stage_manual (MeshContentDownloadTask *self, Transfer *transfer, GFile *source, guint slot, GError **error)
{
  GCancellable *cancel = mesh_task_cancellable (MESH_TASK (self));
  const MeshModOrigin *origin = transfer->item->origin;
  if (transfer->previous && !transfer->item->replace_existing)
    {
      g_set_error (error, G_IO_ERROR, G_IO_ERROR_EXISTS, "A different file named %s is already installed", origin->filename);
      return FALSE;
    }
  GFileType type;
  if (!exists (source, &type, error))
    return FALSE;
  if (type != G_FILE_TYPE_REGULAR)
    {
      g_set_error (error, G_IO_ERROR, G_IO_ERROR_NOT_REGULAR_FILE, "Expected a regular download: %s", origin->filename);
      return FALSE;
    }
  g_autofree gchar *name = g_strdup_printf ("manual-%u", slot);
  g_autofree gchar *path = g_build_filename (self->stage, name, NULL);
  transfer->staged = g_file_new_for_path (path);
  if (!g_file_copy (source, transfer->staged, G_FILE_COPY_NOFOLLOW_SYMLINKS, cancel, NULL, NULL, error))
    return FALSE;
  g_autoptr (GFileInfo) info = g_file_query_info (transfer->staged, "standard::type,standard::size",
                                                  G_FILE_QUERY_INFO_NOFOLLOW_SYMLINKS, cancel, error);
  if (!info)
    return FALSE;
  if (g_file_info_get_file_type (info) != G_FILE_TYPE_REGULAR ||
      (origin->file_size > 0 && g_file_info_get_size (info) != origin->file_size) ||
      (nonempty (origin->sha1) && !match_download (transfer->staged, origin, cancel)))
    {
      g_set_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "Downloaded file does not match %s", origin->filename);
      return FALSE;
    }
  return TRUE;
}

static gboolean
prepare (MeshContentDownloadTask *self, GPtrArray *actions, GError **error)
{
  const gchar *directory = mesh_mod_folder_directory (self->folder);
  if (!mesh_fs_ensure_directory (directory, error) ||
      !mesh_mod_metadata_index_load (mesh_mod_folder_metadata (self->folder), error))
    return FALSE;
  g_autofree gchar *stage = g_build_filename (directory, ".mesh-download-XXXXXX", NULL);
  if (!g_mkdtemp (stage))
    {
      const gint code = errno;
      g_set_error (error, G_IO_ERROR, g_io_error_from_errno (code), "Could not create download staging area: %s", g_strerror (code));
      return FALSE;
    }
  self->stage = g_steal_pointer (&stage);
  self->transfers = g_ptr_array_new_with_free_func (transfer_free);
  g_autoptr (GFile) folder = g_file_new_for_path (directory);
  g_autoptr (GHashTable) files = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, NULL);
  g_autoptr (GHashTable) projects = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, NULL);
  g_autoptr (GHashTable) paths = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, NULL);
  g_autoptr (GPtrArray) reused = g_ptr_array_new_with_free_func (transfer_free);
  g_autoptr (GPtrArray) manual = g_ptr_array_new_with_free_func (transfer_free);
  for (guint i = 0; i < self->items->len; ++i)
    {
      const MeshDownloadItem *item = self->items->pdata[i];
      if (!validate_item (item, error))
        return FALSE;
      g_autofree gchar *filename = filename_key (item->origin->filename);
      g_autofree gchar *project = nonempty (item->origin->platform) && nonempty (item->origin->project_id)
                                      ? g_strconcat (item->origin->platform, ":", item->origin->project_id, NULL)
                                      : NULL;
      if (g_hash_table_contains (files, filename) || (project && g_hash_table_contains (projects, project)))
        continue;
      g_hash_table_add (files, g_steal_pointer (&filename));
      if (project)
        g_hash_table_add (projects, g_steal_pointer (&project));
      Transfer *transfer = g_new0 (Transfer, 1);
      transfer->item = item;
      g_ptr_array_add (self->transfers, transfer);
      if (!find_paths (transfer, folder, error))
        return FALSE;
      g_autofree gchar *name = g_file_get_basename (transfer->target);
      gboolean unique = g_hash_table_add (paths, filename_key (name));
      if (transfer->previous && !same_file (transfer->previous, transfer->target))
        {
          g_autofree gchar *old = g_file_get_basename (transfer->previous);
          unique = g_hash_table_add (paths, filename_key (old)) && unique;
        }
      if (!unique)
        {
          g_set_error (error, G_IO_ERROR, G_IO_ERROR_EXISTS, "Downloads overlap at %s", name);
          return FALSE;
        }
      GFile *local = self->local_files ? g_hash_table_lookup (self->local_files, item->origin->filename) : NULL;
      if (already_installed (self, transfer))
        g_ptr_array_add (reused, g_ptr_array_steal_index (self->transfers, self->transfers->len - 1));
      else if (local)
        {
          if (!stage_manual (self, transfer, local, i, error))
            return FALSE;
          g_ptr_array_add (manual, g_ptr_array_steal_index (self->transfers, self->transfers->len - 1));
        }
      else if (!queue_transfer (self, transfer, actions, error))
        return FALSE;
    }
  for (guint i = 0; i < reused->len; ++i)
    {
      if (!record_install (self, reused->pdata[i], error))
        return FALSE;
      ++self->completed;
    }
  for (guint i = 0; i < manual->len; ++i)
    {
      if (!commit (self, manual->pdata[i], error))
        return FALSE;
      ++self->completed;
    }
  self->total = self->completed + actions->len;
  return TRUE;
}

static void
execute (MeshTask *task)
{
  MeshContentDownloadTask *self = (MeshContentDownloadTask *) task;
  if (mesh_mod_folder_is_read_only (self->folder) ||
      !g_object_replace_data (G_OBJECT (self->folder), "mesh-content-download", NULL, self, NULL, NULL))
    {
      mesh_task_fail_message (task, "The mod folder is read-only or already downloading content");
      return;
    }
  g_autofree gchar *count = g_strdup_printf ("%u", self->items->len);
  g_autofree gchar *status = mesh_format (C_ ("ContentDownloadTask|", "Downloading %1 file(s)..."), (const gchar *const[]){ count, NULL });
  mesh_task_set_status (task, status);
  g_autoptr (GError) error = NULL;
  g_autoptr (GPtrArray) actions = g_ptr_array_new_with_free_func (g_object_unref);
  if (self->items->len && !g_cancellable_is_cancelled (mesh_task_cancellable (task)) &&
      prepare (self, actions, &error))
    {
      g_autofree gchar *details = mesh_net_file_count_details (self->completed, self->total);
      mesh_task_set_details (task, details);
      mesh_task_set_progress (task, self->completed, self->total);
      if (actions->len)
        {
          mesh_net_job_run_with_steps_async (task, mesh_task_status (task), actions, mesh_task_cancellable (task),
                                             progress, self, downloaded, g_object_ref (task));
          return;
        }
    }
  finish_run (self, error);
}

static gboolean
abort_download (MeshTask *task)
{
  g_cancellable_cancel (mesh_task_cancellable (task));
  return TRUE;
}

static void
mesh_content_download_task_class_init (MeshContentDownloadTaskClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = mesh_content_download_task_finalize;
  klass->execute = execute;
  klass->abort = abort_download;
}

static void
mesh_content_download_task_init (MeshContentDownloadTask *self)
{
  (void) self;
}

MeshTask *
mesh_content_download_task_new_manual (SoupSession *session, MeshModFolder *folder, GPtrArray *items, GHashTable *local_files)
{
  MeshContentDownloadTask *self = g_object_new (MESH_TYPE_CONTENT_DOWNLOAD_TASK, NULL);
  self->session = g_object_ref (session);
  self->folder = g_object_ref (folder);
  self->local_files = local_files ? g_hash_table_ref (local_files) : NULL;
  self->items = g_ptr_array_new_full (items->len, (GDestroyNotify) mesh_download_item_free);
  for (guint i = 0; i < items->len; ++i)
    g_ptr_array_add (self->items, mesh_download_item_copy (items->pdata[i]));
  return MESH_TASK (self);
}

MeshTask *
mesh_content_download_task_new (SoupSession *session, MeshModFolder *folder, GPtrArray *items)
{
  return mesh_content_download_task_new_manual (session, folder, items, NULL);
}
