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

#include "mesh-http-meta-cache.h"
#include "mesh-json.h"

typedef struct
{
  gchar *directory;
  GHashTable *entries;
} CacheBase;

struct _MeshCacheEntry
{
  gatomicrefcount refs;
  gchar *base;
  gchar *resource;
  gchar *path;
  gchar *md5;
  gchar *etag;
  gchar *last_modified;
  gint64 local_modified;
  gboolean stale;
};

struct _MeshHttpCache
{
  GObject parent;
  GHashTable *bases;
  GMainContext *context;
  GSource *save_timer;
  gchar *index_path;
  gchar *legacy_index_path;
  gboolean dirty;
};

G_DEFINE_TYPE (MeshHttpCache, mesh_http_cache, G_TYPE_OBJECT)

MeshCacheEntry *
mesh_cache_entry_ref (MeshCacheEntry *entry)
{
  g_atomic_ref_count_inc (&entry->refs);
  return entry;
}

void
mesh_cache_entry_unref (MeshCacheEntry *entry)
{
  if (!entry || !g_atomic_ref_count_dec (&entry->refs))
    return;
  g_free (entry->base);
  g_free (entry->resource);
  g_free (entry->path);
  g_free (entry->md5);
  g_free (entry->etag);
  g_free (entry->last_modified);
  g_free (entry);
}

static void
cache_base_free (gpointer data)
{
  CacheBase *base = data;
  g_free (base->directory);
  g_hash_table_unref (base->entries);
  g_free (base);
}

static void
clear_timer (MeshHttpCache *cache)
{
  if (cache->save_timer)
    {
      g_source_destroy (cache->save_timer);
      g_clear_pointer (&cache->save_timer, g_source_unref);
    }
}

static void
cache_finalize (GObject *object)
{
  MeshHttpCache *cache = MESH_HTTP_CACHE (object);
  clear_timer (cache);
  g_autoptr (GError) error = NULL;
  if (!mesh_http_cache_save (cache, &error))
    g_warning ("Cannot save HTTP cache: %s", error->message);
  g_hash_table_unref (cache->bases);
  g_main_context_unref (cache->context);
  g_free (cache->index_path);
  g_free (cache->legacy_index_path);
  G_OBJECT_CLASS (mesh_http_cache_parent_class)->finalize (object);
}

static void
mesh_http_cache_class_init (MeshHttpCacheClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = cache_finalize;
}

static void
mesh_http_cache_init (MeshHttpCache *cache)
{
  cache->bases = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, cache_base_free);
  cache->context = g_main_context_ref_thread_default ();
}

MeshHttpCache *
mesh_http_cache_new (const gchar *index_path)
{
  MeshHttpCache *cache = g_object_new (MESH_TYPE_HTTP_CACHE, NULL);
  cache->index_path = index_path && *index_path ? mesh_fs_absolute (index_path) : NULL;
  return cache;
}

MeshHttpCache *
mesh_http_cache_new_for_data_dir (const gchar *directory)
{
  g_autofree gchar *legacy = g_build_filename (directory, "metacache", NULL);
  if (!g_file_test (legacy, G_FILE_TEST_IS_REGULAR))
    {
      g_autofree gchar *index = g_build_filename (legacy, "index.json", NULL);
      return mesh_http_cache_new (index);
    }

  g_autofree gchar *index = g_build_filename (directory, "cache", "http-index.json", NULL);
  MeshHttpCache *cache = mesh_http_cache_new (index);
  cache->legacy_index_path = mesh_fs_absolute (legacy);
  return cache;
}

static gboolean
save_later_callback (gpointer data)
{
  MeshHttpCache *cache = data;
  g_clear_pointer (&cache->save_timer, g_source_unref);
  g_autoptr (GError) error = NULL;
  if (!mesh_http_cache_save (cache, &error))
    g_warning ("Cannot save HTTP cache: %s", error->message);
  return G_SOURCE_REMOVE;
}

static void
save_later (MeshHttpCache *cache)
{
  cache->dirty = TRUE;
  if (!cache->index_path)
    return;
  clear_timer (cache);
  cache->save_timer = g_timeout_source_new_seconds (30);
  g_source_set_callback (cache->save_timer, save_later_callback, cache, NULL);
  g_source_attach (cache->save_timer, cache->context);
}

void
mesh_http_cache_add_base (MeshHttpCache *cache, const gchar *name, const gchar *directory)
{
  if (g_hash_table_contains (cache->bases, name))
    return;
  CacheBase *base = g_new (CacheBase, 1);
  base->directory = mesh_fs_absolute (directory);
  base->entries = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, (GDestroyNotify) mesh_cache_entry_unref);
  g_hash_table_insert (cache->bases, g_strdup (name), base);
}

const gchar *
mesh_http_cache_base_path (MeshHttpCache *cache, const gchar *name)
{
  const CacheBase *base = g_hash_table_lookup (cache->bases, name);
  return base ? base->directory : NULL;
}

MeshCacheEntry *
mesh_http_cache_get (MeshHttpCache *cache, const gchar *name, const gchar *resource)
{
  CacheBase *base = g_hash_table_lookup (cache->bases, name);
  MeshCacheEntry *entry = base ? g_hash_table_lookup (base->entries, resource) : NULL;
  return entry ? mesh_cache_entry_ref (entry) : NULL;
}

static MeshCacheEntry *
new_entry (CacheBase *base, const gchar *name, const gchar *resource)
{
  if (!base || !resource || !*resource || g_path_is_absolute (resource))
    return NULL;
  g_autofree gchar *path = mesh_fs_path_inside (base->directory, resource);
  if (!path || g_str_equal (path, base->directory))
    return NULL;
  MeshCacheEntry *entry = g_new0 (MeshCacheEntry, 1);
  g_atomic_ref_count_init (&entry->refs);
  entry->base = g_strdup (name);
  entry->resource = g_strdup (resource);
  entry->path = g_steal_pointer (&path);
  entry->stale = TRUE;
  return entry;
}

static gboolean
modified_time (const gchar *path, gint64 *modified)
{
  g_autoptr (GFile) file = g_file_new_for_path (path);
  const gchar *attrs = "standard::type,access::can-read,time::modified,time::modified-usec";
  g_autoptr (GFileInfo) info = g_file_query_info (file, attrs, G_FILE_QUERY_INFO_NOFOLLOW_SYMLINKS, NULL, NULL);
  if (!info || g_file_info_get_file_type (info) != G_FILE_TYPE_REGULAR ||
      (g_file_info_has_attribute (info, G_FILE_ATTRIBUTE_ACCESS_CAN_READ) &&
       !g_file_info_get_attribute_boolean (info, G_FILE_ATTRIBUTE_ACCESS_CAN_READ)))
    return FALSE;
  const guint64 seconds = g_file_info_get_attribute_uint64 (info, G_FILE_ATTRIBUTE_TIME_MODIFIED);
  const guint32 micros = g_file_info_get_attribute_uint32 (info, G_FILE_ATTRIBUTE_TIME_MODIFIED_USEC);
  if (seconds > ((guint64) G_MAXINT64 - micros / 1000) / 1000)
    return FALSE;
  *modified = seconds * 1000 + micros / 1000;
  return TRUE;
}

static gchar *
file_md5 (const gchar *path)
{
  g_autoptr (GFile) file = g_file_new_for_path (path);
  g_autoptr (GFileInputStream) stream = g_file_read (file, NULL, NULL);
  if (!stream)
    return NULL;
  g_autoptr (GChecksum) checksum = g_checksum_new (G_CHECKSUM_MD5);
  guint8 bytes[64 * 1024];
  gssize count;
  while ((count = g_input_stream_read (G_INPUT_STREAM (stream), bytes, sizeof (bytes), NULL, NULL)) > 0)
    g_checksum_update (checksum, bytes, count);
  return count == 0 ? g_strdup (g_checksum_get_string (checksum)) : NULL;
}

MeshCacheEntry *
mesh_http_cache_resolve (MeshHttpCache *cache, const gchar *name, const gchar *resource, const gchar *expected_etag)
{
  CacheBase *base = g_hash_table_lookup (cache->bases, name);
  g_autoptr (MeshCacheEntry) entry = mesh_http_cache_get (cache, name, resource);
  if (!entry)
    return new_entry (base, name, resource);

  gint64 modified;
  gboolean valid = modified_time (entry->path, &modified) &&
                   (!expected_etag || !*expected_etag || g_strcmp0 (entry->etag, expected_etag) == 0);
  if (valid && modified != entry->local_modified)
    {
      g_autofree gchar *md5 = file_md5 (entry->path);
      valid = md5 && g_strcmp0 (md5, entry->md5) == 0;
      if (valid)
        {
          entry->local_modified = modified;
          save_later (cache);
        }
    }
  if (valid)
    return g_steal_pointer (&entry);
  g_hash_table_remove (base->entries, resource);
  save_later (cache);
  return new_entry (base, name, resource);
}

const gchar *
mesh_cache_entry_path (MeshCacheEntry *entry)
{
  return entry->path;
}

const gchar *
mesh_cache_entry_etag (MeshCacheEntry *entry)
{
  return entry->etag;
}

const gchar *
mesh_cache_entry_last_modified (MeshCacheEntry *entry)
{
  return entry->last_modified;
}

gboolean
mesh_cache_entry_is_stale (MeshCacheEntry *entry)
{
  return entry->stale;
}

void
mesh_cache_entry_set_stale (MeshCacheEntry *entry, gboolean stale)
{
  entry->stale = stale;
}

void
mesh_http_cache_evict (MeshHttpCache *cache, MeshCacheEntry *entry)
{
  if (entry)
    {
      mesh_cache_entry_set_stale (entry, TRUE);
      save_later (cache);
    }
}

static void
replace_text (gchar **field, const gchar *text)
{
  gchar *copy = g_strdup (text);
  g_free (*field);
  *field = copy;
}

gboolean
mesh_http_cache_update (MeshHttpCache *cache, MeshCacheEntry *entry, const gchar *md5, const gchar *etag, const gchar *last_modified)
{
  CacheBase *base = g_hash_table_lookup (cache->bases, entry->base);
  if (!base || !modified_time (entry->path, &entry->local_modified))
    return FALSE;
  if (md5)
    replace_text (&entry->md5, md5);
  if (etag)
    replace_text (&entry->etag, etag);
  if (last_modified)
    replace_text (&entry->last_modified, last_modified);
  entry->stale = FALSE;
  g_hash_table_replace (base->entries, g_strdup (entry->resource), mesh_cache_entry_ref (entry));
  save_later (cache);
  return TRUE;
}

gboolean
mesh_http_cache_load (MeshHttpCache *cache, GError **error)
{
  if (!cache->index_path)
    return TRUE;
  g_autoptr (GError) failure = NULL;
  g_autoptr (JsonNode) node = mesh_json_read (cache->index_path, TRUE, &failure);
  if (!node && cache->legacy_index_path && g_error_matches (failure, G_FILE_ERROR, G_FILE_ERROR_NOENT))
    {
      g_clear_error (&failure);
      node = mesh_json_read (cache->legacy_index_path, TRUE, &failure);
    }
  if (!node)
    {
      if (g_error_matches (failure, G_FILE_ERROR, G_FILE_ERROR_NOENT))
        return TRUE;
      g_propagate_error (error, g_steal_pointer (&failure));
      return FALSE;
    }

  JsonObject *root = mesh_json_require_object (node, "HTTP cache", error);
  if (!root)
    return FALSE;
  const gchar *version = json_object_get_string_member_with_default (root, "version", "");
  JsonNode *entries = json_object_get_member (root, "entries");
  if (!g_str_equal (version, "1") || !entries || !JSON_NODE_HOLDS_ARRAY (entries))
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "Invalid HTTP cache index");
      return FALSE;
    }
  JsonArray *items = json_node_get_array (entries);
  for (guint i = 0; i < json_array_get_length (items); ++i)
    {
      JsonNode *item = json_array_get_element (items, i);
      if (!JSON_NODE_HOLDS_OBJECT (item))
        continue;
      JsonObject *object = json_node_get_object (item);
      const gchar *name = json_object_get_string_member_with_default (object, "base", "");
      const gchar *path = json_object_get_string_member_with_default (object, "path", "");
      CacheBase *base = g_hash_table_lookup (cache->bases, name);
      MeshCacheEntry *entry = new_entry (base, name, path);
      if (!entry)
        continue;
      entry->md5 = g_strdup (json_object_get_string_member_with_default (object, "md5sum", ""));
      entry->etag = g_strdup (json_object_get_string_member_with_default (object, "etag", ""));
      entry->last_modified = g_strdup (json_object_get_string_member_with_default (object, "remote_changed_timestamp", ""));
      entry->local_modified = json_object_get_int_member_with_default (object, "last_changed_timestamp", 0);
      entry->stale = FALSE;
      g_hash_table_replace (base->entries, g_strdup (path), entry);
    }
  return TRUE;
}

gboolean
mesh_http_cache_save (MeshHttpCache *cache, GError **error)
{
  if (!cache->index_path || !cache->dirty)
    return TRUE;
  JsonArray *items = json_array_new ();
  GHashTableIter base_iterator;
  gpointer base_value, entry_value;
  g_hash_table_iter_init (&base_iterator, cache->bases);
  while (g_hash_table_iter_next (&base_iterator, NULL, &base_value))
    {
      CacheBase *base = base_value;
      GHashTableIter entry_iterator;
      g_hash_table_iter_init (&entry_iterator, base->entries);
      while (g_hash_table_iter_next (&entry_iterator, NULL, &entry_value))
        {
          const MeshCacheEntry *entry = entry_value;
          if (entry->stale)
            continue;
          JsonObject *item = json_object_new ();
          json_object_set_string_member (item, "base", entry->base);
          json_object_set_string_member (item, "path", entry->resource);
          json_object_set_string_member (item, "md5sum", entry->md5 ? entry->md5 : "");
          json_object_set_string_member (item, "etag", entry->etag ? entry->etag : "");
          json_object_set_int_member (item, "last_changed_timestamp", entry->local_modified);
          mesh_json_write_string (item, "remote_changed_timestamp", entry->last_modified);
          json_array_add_object_element (items, item);
        }
    }
  JsonObject *root = json_object_new ();
  json_object_set_string_member (root, "version", "1");
  json_object_set_array_member (root, "entries", items);
  g_autoptr (JsonNode) node = json_node_new (JSON_NODE_OBJECT);
  json_node_take_object (node, root);
  if (!mesh_json_write (node, cache->index_path, error))
    return FALSE;
  cache->dirty = FALSE;
  return TRUE;
}
