#pragma once

#include <gio/gio.h>

G_BEGIN_DECLS

#define MESH_TYPE_HTTP_CACHE (mesh_http_cache_get_type ())
G_DECLARE_FINAL_TYPE (MeshHttpCache, mesh_http_cache, MESH, HTTP_CACHE, GObject)

typedef struct _MeshCacheEntry MeshCacheEntry;

MeshHttpCache *mesh_http_cache_new (const gchar *index_path);
MeshHttpCache *mesh_http_cache_new_for_data_dir (const gchar *directory);
void mesh_http_cache_add_base (MeshHttpCache *cache, const gchar *base, const gchar *directory);
const gchar *mesh_http_cache_base_path (MeshHttpCache *cache, const gchar *base);
MeshCacheEntry *mesh_http_cache_get (MeshHttpCache *cache, const gchar *base, const gchar *resource);
MeshCacheEntry *mesh_http_cache_resolve (MeshHttpCache *cache, const gchar *base, const gchar *resource, const gchar *expected_etag);
void mesh_http_cache_evict (MeshHttpCache *cache, MeshCacheEntry *entry);
gboolean mesh_http_cache_load (MeshHttpCache *cache, GError **error);
gboolean mesh_http_cache_save (MeshHttpCache *cache, GError **error);

MeshCacheEntry *mesh_cache_entry_ref (MeshCacheEntry *entry);
void mesh_cache_entry_unref (MeshCacheEntry *entry);
const gchar *mesh_cache_entry_path (MeshCacheEntry *entry);
const gchar *mesh_cache_entry_etag (MeshCacheEntry *entry);
const gchar *mesh_cache_entry_last_modified (MeshCacheEntry *entry);
gboolean mesh_cache_entry_is_stale (MeshCacheEntry *entry);
void mesh_cache_entry_set_stale (MeshCacheEntry *entry, gboolean stale);
gboolean mesh_http_cache_update (MeshHttpCache *cache, MeshCacheEntry *entry, const gchar *md5, const gchar *etag, const gchar *last_modified);

/* HTTP metadata belongs to the owning main context. Entry references can outlive the cache. */
G_DEFINE_AUTOPTR_CLEANUP_FUNC (MeshCacheEntry, mesh_cache_entry_unref)

G_END_DECLS
