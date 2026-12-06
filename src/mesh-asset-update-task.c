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

#include "mesh-asset-update-task.h"

#include "mesh-assets-utils.h"
#include "mesh-net-job.h"

struct _MeshAssetUpdateTask
{
  MeshTask parent_instance;
  SoupSession *session;
  MeshHttpCache *cache;
  gchar *root;
  gchar *id;
  gchar *uri;
  gchar *sha1;
  gchar *object_repository;
  gint64 size;
  guint completed;
  guint planned;
};

G_DEFINE_FINAL_TYPE (MeshAssetUpdateTask, mesh_asset_update_task, MESH_TYPE_TASK)

static void
finalize (GObject *object)
{
  MeshAssetUpdateTask *task = MESH_ASSET_UPDATE_TASK (object);
  g_clear_object (&task->session);
  g_clear_object (&task->cache);
  g_free (task->root);
  g_free (task->id);
  g_free (task->uri);
  g_free (task->sha1);
  g_free (task->object_repository);
  G_OBJECT_CLASS (mesh_asset_update_task_parent_class)->finalize (object);
}

static gboolean
validate_index (GBytes *bytes, gpointer data, GError **error)
{
  (void) data;
  g_autoptr (MeshAssetsIndex) index = mesh_assets_index_parse (bytes, error);
  return index != NULL;
}

static void
finish_error (MeshTask *task, const GError *error)
{
  if (g_error_matches (error, G_IO_ERROR, G_IO_ERROR_CANCELLED))
    mesh_task_aborted (task);
  else
    mesh_task_fail (task, error);
}

static void
objects_done (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) source;
  g_autoptr (MeshTask) task = data;
  g_autoptr (GError) error = NULL;
  g_autoptr (GPtrArray) responses = mesh_net_job_run_finish (result, NULL, &error);
  if (responses)
    mesh_task_succeed (task);
  else
    finish_error (task, error);
}

static void
objects_progress (guint index, MeshNetPartState state, guint attempt, guint64 received, gint64 total, gpointer data)
{
  (void) index;
  (void) attempt;
  (void) received;
  (void) total;
  MeshAssetUpdateTask *task = data;
  if (state == MESH_NET_PART_SUCCEEDED)
    {
      ++task->completed;
      g_autofree gchar *details = mesh_net_file_count_details (task->completed, task->planned);
      mesh_task_set_details (MESH_TASK (task), details);
      mesh_task_set_progress (MESH_TASK (task), task->completed, task->planned);
    }
}

static void
index_done (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (MeshAssetUpdateTask) self = data;
  MeshTask *task = MESH_TASK (self);
  g_autoptr (GError) error = NULL;
  g_autoptr (MeshNetResponse) response = mesh_net_action_run_finish (MESH_NET_ACTION (source), result, &error);
  g_autoptr (MeshAssetsIndex) index = response ? mesh_assets_index_read (self->root, self->id, &error) : NULL;
  if (!index)
    {
      finish_error (task, error);
      return;
    }

  g_autoptr (GPtrArray) actions = mesh_assets_downloads (index, self->root, self->object_repository, self->session);
  if (!actions->len)
    {
      mesh_task_succeed (task);
      return;
    }
  mesh_task_set_status (task, "Downloading Minecraft assets");
  self->completed = 0;
  self->planned = actions->len;
  g_autofree gchar *details = mesh_net_file_count_details (0, actions->len);
  mesh_task_set_details (task, details);
  mesh_task_set_progress (task, 0, actions->len);
  mesh_net_job_run_with_steps_async (task, "Minecraft assets", actions, mesh_task_cancellable (task),
                                     objects_progress, self, objects_done, g_object_ref (task));
}

static void
execute (MeshTask *task)
{
  MeshAssetUpdateTask *self = MESH_ASSET_UPDATE_TASK (task);
  g_autoptr (GError) error = NULL;
  g_autofree gchar *path = mesh_assets_index_path (self->root, self->id, &error);
  if (!path)
    {
      mesh_task_fail (task, error);
      return;
    }
  if (!self->uri || !*self->uri)
    {
      mesh_task_fail_message (task, "The Minecraft asset index has no download URL");
      return;
    }

  g_autofree gchar *base = g_path_get_dirname (path);
  const gchar *cache_base = self->cache ? mesh_http_cache_base_path (self->cache, "asset_indexes") : NULL;
  gboolean use_cache = g_strcmp0 (base, cache_base) == 0;
  g_autofree gchar *filename = g_path_get_basename (path);
  g_autoptr (MeshCacheEntry) entry = use_cache ? mesh_http_cache_resolve (self->cache, "asset_indexes", filename, NULL) : NULL;
  MeshDownloadFlags flags = MESH_DOWNLOAD_DEFAULT;
  if (entry)
    {
      g_autoptr (MeshAssetsIndex) local = mesh_assets_index_read (self->root, self->id, NULL);
      if (!local)
        flags = MESH_DOWNLOAD_IGNORE_CACHE;
      mesh_cache_entry_set_stale (entry, TRUE);
    }
  MeshDownloadOptions options = {
    .uri = self->uri,
    .destination = path,
    .cache = use_cache ? self->cache : NULL,
    .entry = entry,
    .flags = flags,
    .validate_body = validate_index,
    .validation = {
        .has_maximum_size = TRUE,
        .maximum_size = self->size >= 0 ? (guint64) self->size : 64 * 1024 * 1024,
        .require_exact_size = self->size >= 0,
        .algorithm = G_CHECKSUM_SHA1,
        .expected_digest = self->sha1 && *self->sha1 ? self->sha1 : NULL,
    },
  };
  mesh_task_set_status (task, "Updating the Minecraft asset index");
  g_autoptr (MeshNetAction) download = mesh_download_new (self->session, &options);
  mesh_net_action_run_async (download, mesh_task_cancellable (task), NULL, NULL, index_done, g_object_ref (self));
}

static gboolean
abort_task (MeshTask *task)
{
  g_cancellable_cancel (mesh_task_cancellable (task));
  return TRUE;
}

static void
mesh_asset_update_task_class_init (MeshAssetUpdateTaskClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = finalize;
  MESH_TASK_CLASS (klass)->execute = execute;
  MESH_TASK_CLASS (klass)->abort = abort_task;
}

static void
mesh_asset_update_task_init (MeshAssetUpdateTask *self)
{
  (void) self;
}

MeshTask *
mesh_asset_update_task_new (const gchar *assets_root, const MeshMojangDownloadInfo *index, const gchar *object_repository, SoupSession *session, MeshHttpCache *cache)
{
  g_return_val_if_fail (index && SOUP_IS_SESSION (session), NULL);
  MeshAssetUpdateTask *task = g_object_new (MESH_TYPE_ASSET_UPDATE_TASK, NULL);
  task->root = mesh_fs_absolute (assets_root);
  task->id = g_strdup (mesh_mojang_asset_index_id (index));
  task->uri = g_strdup (mesh_mojang_download_uri (index));
  task->sha1 = g_strdup (mesh_mojang_download_sha1 (index));
  task->size = mesh_mojang_download_size (index);
  task->object_repository = g_strdup (object_repository);
  task->session = g_object_ref (session);
  task->cache = cache ? g_object_ref (cache) : NULL;
  return MESH_TASK (task);
}
