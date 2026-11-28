#include "net/MetaCacheSink.h"

gboolean mesh_net_cache_can_revalidate(MeshCacheEntry *entry)
{
    return entry && mesh_net_file_has_data(mesh_cache_entry_path(entry));
}

void mesh_net_cache_complete(MeshHttpCache *cache, MeshCacheEntry *entry, const gchar *md5,
                              const gchar *etag, const gchar *last_modified)
{
    if (cache && entry)
        mesh_http_cache_update(cache, entry, md5, etag, last_modified);
}
