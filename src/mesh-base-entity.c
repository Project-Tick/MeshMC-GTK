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

#include "mesh-base-entity.h"
#include "mesh-config.h"
#include "mesh-file-system.h"
#include "mesh-strings.h"
#include "mesh-update-step.h"
#ifdef MESH_META_HTTP
#include "mesh-download.h"
#endif

enum
{
  MAX_METADATA_BYTES = 32 * 1024 * 1024
};

struct _MeshMetaSource
{
  grefcount refs;
  gchar *directory;
  gchar **urls;
  SoupSession *session;
  MeshHttpCache *cache;
  MeshMirrors *mirrors;
};

MeshMetaSource *
mesh_meta_source_new (const gchar *directory, SoupSession *session, MeshHttpCache *cache, MeshMirrors *mirrors, const gchar *const *base_urls)
{
  MeshMetaSource *source = g_new0 (MeshMetaSource, 1);
  g_ref_count_init (&source->refs);
  const gchar *cached = cache ? mesh_http_cache_base_path (cache, "meta") : NULL;
  source->directory = g_canonicalize_filename (directory ? directory : cached ? cached
                                                                              : "meta",
                                               NULL);
  if (cache && (!cached || g_strcmp0 (cached, source->directory) == 0))
    {
      mesh_http_cache_add_base (cache, "meta", source->directory);
      source->cache = g_object_ref (cache);
    }
  source->session = session ? g_object_ref (session) : NULL;
  source->mirrors = mirrors ? mesh_mirrors_ref (mirrors) : NULL;
  source->urls = g_strdupv ((gchar **) (base_urls && *base_urls ? base_urls : mesh_build_config.meta_mirrors));
  return source;
}

MeshMetaSource *
mesh_meta_source_ref (MeshMetaSource *source)
{
  g_ref_count_inc (&source->refs);
  return source;
}

void
mesh_meta_source_unref (MeshMetaSource *source)
{
  if (g_ref_count_dec (&source->refs))
    {
      g_free (source->directory);
      g_strfreev (source->urls);
      g_clear_object (&source->session);
      g_clear_object (&source->cache);
      g_clear_pointer (&source->mirrors, mesh_mirrors_unref);
      g_free (source);
    }
}

typedef struct
{
  GPtrArray *waiters;
  GObject *owner;
  MeshMetaEntity *root;
  MeshMetaEntity *parent;
  GError *error;
  MeshMetaFetch fetch;
  gboolean forced;
  gboolean refreshed;
  guint attempts;
} Update;

struct _MeshMetaEntity
{
  GObject parent_instance;
  GWeakRef parent;
  GWeakRef owner;
  MeshMetaSource *source;
  gchar *filename;
  gchar *expected;
  gchar *loaded_digest;
  gchar *path;
  MeshMetaParse parse;
  Update *update;
  gint64 fetched;
  gint64 failed;
};

G_DEFINE_TYPE (MeshMetaEntity, mesh_meta_entity, G_TYPE_OBJECT)

static void
mesh_meta_entity_finalize (GObject *object)
{
  MeshMetaEntity *entity = MESH_META_ENTITY (object);
  g_weak_ref_clear (&entity->parent);
  g_weak_ref_clear (&entity->owner);
  mesh_meta_source_unref (entity->source);
  g_free (entity->filename);
  g_free (entity->expected);
  g_free (entity->loaded_digest);
  g_free (entity->path);
  G_OBJECT_CLASS (mesh_meta_entity_parent_class)->finalize (object);
}
static void
mesh_meta_entity_class_init (MeshMetaEntityClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = mesh_meta_entity_finalize;
}
static void
mesh_meta_entity_init (MeshMetaEntity *entity)
{
  g_weak_ref_init (&entity->parent, NULL);
  g_weak_ref_init (&entity->owner, NULL);
}

MeshMetaEntity *
mesh_meta_entity_new (MeshMetaSource *source, MeshMetaEntity *parent, const gchar *filename, GObject *owner, MeshMetaParse parse)
{
  g_autofree gchar *path = mesh_fs_path_inside (source->directory, filename);
  g_return_val_if_fail (path && g_str_has_suffix (filename, ".json"), NULL);
  MeshMetaEntity *entity = g_object_new (MESH_TYPE_META_ENTITY, NULL);
  g_weak_ref_set (&entity->parent, parent);
  g_weak_ref_set (&entity->owner, owner);
  entity->source = mesh_meta_source_ref (source);
  entity->filename = g_strdup (filename);
  entity->path = g_steal_pointer (&path);
  entity->parse = parse;
  return entity;
}

MeshMetaSource *
mesh_meta_entity_source (MeshMetaEntity *entity)
{
  return entity->source;
}
const gchar *
mesh_meta_entity_filename (MeshMetaEntity *entity)
{
  return entity->filename;
}
const gchar *
mesh_meta_entity_sha256 (MeshMetaEntity *entity)
{
  return entity->expected;
}
void
mesh_meta_entity_set_sha256 (MeshMetaEntity *entity, const gchar *hex)
{
  g_autofree gchar *lower = hex && *hex ? g_ascii_strdown (hex, -1) : NULL;
  mesh_strings_set (&entity->expected, lower);
}
gboolean
mesh_meta_entity_current (MeshMetaEntity *entity)
{
  return entity->expected && g_strcmp0 (entity->expected, entity->loaded_digest) == 0;
}
gboolean
mesh_meta_entity_loaded (MeshMetaEntity *entity)
{
  return entity->loaded_digest != NULL;
}
gboolean
mesh_meta_entity_loading (MeshMetaEntity *entity)
{
  return entity->update != NULL;
}

static gboolean
parse_bytes (MeshMetaEntity *entity, GBytes *bytes, gboolean apply, GError **error)
{
  g_autoptr (GObject) owner = g_weak_ref_get (&entity->owner);
  if (!owner)
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_CLOSED, "Metadata model has been closed");
      return FALSE;
    }
  if (g_bytes_get_size (bytes) > MAX_METADATA_BYTES)
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_NO_SPACE, "Metadata file exceeds its size limit");
      return FALSE;
    }
  g_autoptr (JsonNode) tree = mesh_json_parse (bytes, TRUE, error);
  JsonObject *root = tree ? mesh_json_require_object (tree, entity->filename, error) : NULL;
  return root && entity->parse (owner, root, apply, error);
}

gboolean
mesh_meta_entity_apply (MeshMetaEntity *entity, GBytes *bytes, GError **error)
{
  if (!parse_bytes (entity, bytes, TRUE, error))
    return FALSE;
  g_free (entity->loaded_digest);
  entity->loaded_digest = g_compute_checksum_for_bytes (G_CHECKSUM_SHA256, bytes);
  return TRUE;
}

static GBytes *
read_local (MeshMetaEntity *entity, GError **error)
{
  g_autoptr (GFile) file = g_file_new_for_path (entity->path);
  return mesh_fs_read_limited (file, MAX_METADATA_BYTES, NULL, error);
}

gboolean
mesh_meta_entity_load_local (MeshMetaEntity *entity, GError **error)
{
  g_autoptr (GBytes) bytes = read_local (entity, error);
  return bytes && mesh_meta_entity_apply (entity, bytes, error);
}

#ifdef MESH_META_HTTP
static gboolean
is_root (MeshMetaEntity *entity)
{
  return g_str_equal (entity->filename, "index.json");
}

static MeshMetaEntity *
find_root (MeshMetaEntity *entity)
{
  g_autoptr (MeshMetaEntity) cursor = g_object_ref (entity);
  while (!is_root (cursor))
    {
      MeshMetaEntity *parent = g_weak_ref_get (&cursor->parent);
      if (!parent)
        return NULL;
      g_object_unref (cursor);
      cursor = parent;
    }
  return g_steal_pointer (&cursor);
}

static void
complete (MeshMetaEntity *entity, gboolean success)
{
  g_autoptr (MeshMetaEntity) guard = g_object_ref (entity);
  Update *update = g_steal_pointer (&entity->update);
  for (guint i = 0; i < update->waiters->len; ++i)
    {
      GTask *task = update->waiters->pdata[i];
      if (g_task_return_error_if_cancelled (task))
        continue;
      if (success)
        g_task_return_boolean (task, TRUE);
      else if (update->error)
        g_task_return_error (task, g_error_copy (update->error));
      else
        g_task_return_new_error (task, G_IO_ERROR, G_IO_ERROR_NOT_FOUND, "Metadata is unavailable: %s", entity->filename);
    }
  g_ptr_array_unref (update->waiters);
  g_clear_error (&update->error);
  g_clear_object (&update->parent);
  g_clear_object (&update->root);
  g_object_unref (update->owner);
  g_free (update);
}

static void advance (MeshMetaEntity *entity);
static void fetch (MeshMetaEntity *entity);
static void load_async (MeshMetaEntity *entity, MeshNetMode mode, gboolean force, GCancellable *cancel, GAsyncReadyCallback callback, gpointer data);

static void
parent_ready (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) source;
  (void) result;
  g_autoptr (MeshMetaEntity) entity = data;
  advance (entity);
}

static void
prepare_parent (MeshMetaEntity *entity)
{
  Update *update = entity->update;
  if (update->parent)
    load_async (update->parent, MESH_NET_ONLINE, FALSE, NULL, parent_ready, g_object_ref (entity));
  else
    advance (entity);
}

static void
root_ready (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) source;
  (void) result;
  g_autoptr (MeshMetaEntity) entity = data;
  prepare_parent (entity);
}

static gboolean
validate_response (GBytes *bytes, gpointer data, GError **error)
{
  MeshMetaEntity *entity = data;
  g_autoptr (GError) reason = NULL;
  if (parse_bytes (entity, bytes, FALSE, &reason))
    return TRUE;
  g_set_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "Invalid %s: %s", entity->filename,
               reason ? reason->message : "Invalid document");
  return FALSE;
}

static void
fetched (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (MeshMetaEntity) entity = data;
  Update *update = entity->update;
  g_autoptr (GError) error = NULL;
  g_autoptr (MeshNetResponse) response = mesh_net_action_run_finish (MESH_NET_ACTION (source), result, &error);
  if (response)
    {
      g_autoptr (GBytes) body = response->body ? g_bytes_ref (response->body) : read_local (entity, &error);
      if (body && mesh_meta_entity_apply (entity, body, &error))
        {
          if (is_root (entity))
            {
              entity->fetched = g_get_monotonic_time ();
              entity->failed = 0;
            }
          complete (entity, TRUE);
          return;
        }
      update->fetch = MESH_META_FETCH_REFUSED;
    }
  else
    {
      update->fetch = g_error_matches (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA) ||
                              g_error_matches (error, G_IO_ERROR, G_IO_ERROR_NOT_FOUND)
                          ? MESH_META_FETCH_REFUSED
                          : MESH_META_FETCH_FAILED;
      const gboolean transient = (error && error->domain == G_RESOLVER_ERROR) ||
                                 g_error_matches (error, G_IO_ERROR, G_IO_ERROR_TIMED_OUT) ||
                                 g_error_matches (error, G_IO_ERROR, G_IO_ERROR_CONNECTION_REFUSED) ||
                                 g_error_matches (error, G_IO_ERROR, G_IO_ERROR_CONNECTION_CLOSED) ||
                                 g_error_matches (error, G_IO_ERROR, G_IO_ERROR_FAILED);
      if (transient && update->attempts < 4)
        {
          fetch (entity);
          return;
        }
    }
  if (is_root (entity))
    entity->failed = g_get_monotonic_time ();
  g_clear_error (&update->error);
  update->error = g_steal_pointer (&error);
  advance (entity);
}

static void
fetch (MeshMetaEntity *entity)
{
  ++entity->update->attempts;
  MeshMetaSource *source = entity->source;
  g_autoptr (GPtrArray) urls = g_ptr_array_new_with_free_func (g_free);
  g_autofree gchar *escaped = g_uri_escape_string (entity->filename, "/", FALSE);
  for (gchar **base = source->urls; *base; ++base)
    {
      g_autofree gchar *directory = g_str_has_suffix (*base, "/") ? g_strdup (*base) : g_strconcat (*base, "/", NULL);
      gchar *url = g_uri_resolve_relative (directory, escaped, G_URI_FLAGS_NONE, NULL);
      if (url)
        g_ptr_array_add (urls, url);
    }
  if (!urls->len)
    {
      entity->update->fetch = MESH_META_FETCH_FAILED;
      entity->update->error = g_error_new_literal (G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT, "No valid metadata URL");
      advance (entity);
      return;
    }
  g_ptr_array_add (urls, NULL);

  g_autoptr (MeshCacheEntry) entry = NULL;
  if (!entity->expected && source->cache)
    {
      entry = mesh_http_cache_resolve (source->cache, "meta", entity->filename, NULL);
      if (entry)
        mesh_cache_entry_set_stale (entry, TRUE);
    }
  gboolean conditional = FALSE;
  if (entry && mesh_meta_entity_loaded (entity))
    {
      g_autoptr (GBytes) cached = read_local (entity, NULL);
      g_autofree gchar *digest = cached ? g_compute_checksum_for_bytes (G_CHECKSUM_SHA256, cached) : NULL;
      conditional = g_strcmp0 (digest, entity->loaded_digest) == 0;
    }
  const MeshDownloadOptions options = {
    .uri = urls->pdata[0],
    .destination = entity->path,
    .explicit_mirrors = urls->len > 2 ? (const gchar *const *) urls->pdata : NULL,
    .mirrors = source->mirrors,
    .cache = entry ? source->cache : NULL,
    .entry = entry,
    .validation = { .has_maximum_size = TRUE, .maximum_size = MAX_METADATA_BYTES, .algorithm = G_CHECKSUM_SHA256, .expected_digest = entity->expected },
    .flags = conditional ? MESH_DOWNLOAD_DEFAULT : MESH_DOWNLOAD_IGNORE_CACHE,
    .stall_timeout_ms = 15000,
    .validate_body = validate_response,
    .validation_data = entity,
  };
  g_autoptr (MeshNetAction) action = mesh_download_new (source->session, &options);
  mesh_net_action_run_async (action, NULL, NULL, NULL, fetched, g_object_ref (entity));
}

static gint64
age (gint64 timestamp)
{
  return timestamp ? (g_get_monotonic_time () - timestamp) / 1000 : -1;
}

static void
advance (MeshMetaEntity *entity)
{
  Update *update = entity->update;
  MeshMetaEntity *root = update->root;
  const MeshMetaUpdateState state = {
    .is_root = is_root (entity),
    .root_fetched_ago = root ? age (root->fetched) : -1,
    .root_failed_ago = root ? age (root->failed) : -1,
    .root_busy = root && root->update,
    .forced = update->forced,
    .current = mesh_meta_entity_current (entity),
    .has_local = mesh_meta_entity_loaded (entity),
    .fetch = update->fetch,
    .root_refreshed = !root || update->refreshed,
  };
  switch (mesh_meta_next_update (&state))
    {
    case MESH_META_DONE:
      complete (entity, state.has_local);
      break;
    case MESH_META_USE_LOCAL:
      complete (entity, TRUE);
      break;
    case MESH_META_FAIL:
      complete (entity, FALSE);
      break;
    case MESH_META_WAIT_FOR_PARENT:
      prepare_parent (entity);
      break;
    case MESH_META_FETCH:
      fetch (entity);
      break;
    case MESH_META_REFRESH_ROOT:
      update->refreshed = TRUE;
      update->attempts = 0;
      update->fetch = MESH_META_FETCH_NOT_YET;
      load_async (root, MESH_NET_ONLINE, TRUE, NULL, root_ready, g_object_ref (entity));
      break;
    }
}
#endif

static void
load_async (MeshMetaEntity *entity, MeshNetMode mode, gboolean force, GCancellable *cancel, GAsyncReadyCallback callback, gpointer data)
{
  g_autoptr (GTask) task = g_task_new (entity, cancel, callback, data);
  g_task_set_source_tag (task, load_async);
  if (g_task_return_error_if_cancelled (task))
    return;
  g_autoptr (GError) local_error = NULL;
  if (!mesh_meta_entity_loaded (entity))
    mesh_meta_entity_load_local (entity, &local_error);
  if (mode == MESH_NET_OFFLINE || !entity->source->session)
    {
      if (mesh_meta_entity_loaded (entity))
        g_task_return_boolean (task, TRUE);
      else if (local_error)
        g_task_return_error (task, g_steal_pointer (&local_error));
      else
        g_task_return_new_error (task, G_IO_ERROR, G_IO_ERROR_NOT_FOUND, "Metadata is unavailable: %s", entity->filename);
      return;
    }
#ifdef MESH_META_HTTP
  if (entity->update)
    {
      g_ptr_array_add (entity->update->waiters, g_steal_pointer (&task));
      return;
    }
  g_autoptr (GObject) owner = g_weak_ref_get (&entity->owner);
  if (!owner)
    {
      g_task_return_new_error (task, G_IO_ERROR, G_IO_ERROR_CLOSED, "Metadata model has been closed");
      return;
    }
  Update *update = g_new0 (Update, 1);
  update->owner = g_steal_pointer (&owner);
  update->root = find_root (entity);
  update->parent = g_weak_ref_get (&entity->parent);
  update->forced = force;
  update->waiters = g_ptr_array_new_with_free_func (g_object_unref);
  g_ptr_array_add (update->waiters, g_steal_pointer (&task));
  entity->update = update;
  prepare_parent (entity);
#else
  (void) force;
  if (mesh_meta_entity_loaded (entity))
    g_task_return_boolean (task, TRUE);
  else
    g_task_return_new_error (task, G_IO_ERROR, G_IO_ERROR_NOT_SUPPORTED, "Metadata downloads require libsoup");
#endif
}

void
mesh_meta_entity_load_async (MeshMetaEntity *entity, MeshNetMode mode, GCancellable *cancel, GAsyncReadyCallback callback, gpointer data)
{
  load_async (entity, mode, FALSE, cancel, callback, data);
}

gboolean
mesh_meta_entity_load_finish (MeshMetaEntity *entity, GAsyncResult *result, GError **error)
{
  g_return_val_if_fail (g_task_is_valid (result, entity), FALSE);
  return g_task_propagate_boolean (G_TASK (result), error);
}
