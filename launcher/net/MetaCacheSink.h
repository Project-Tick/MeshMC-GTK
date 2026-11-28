#pragma once

#include "net/FileSink.h"
#include "net/HttpMetaCache.h"

G_BEGIN_DECLS

gboolean mesh_net_cache_can_revalidate(MeshCacheEntry *entry);
void mesh_net_cache_complete(MeshHttpCache *cache, MeshCacheEntry *entry, const gchar *md5,
                              const gchar *etag, const gchar *last_modified);

G_END_DECLS
