#pragma once
#include "mesh-skin-types.h"

typedef struct _SoupSession SoupSession;

#define MESH_TYPE_CAPE_CACHE (mesh_cape_cache_get_type ())
G_DECLARE_FINAL_TYPE (MeshCapeCache, mesh_cape_cache, MESH, CAPE_CACHE, GObject)

/* Reads and writes the existing capes.dat wire format. Signal: cape-ready (id). */
MeshCapeCache *mesh_cape_cache_new (const gchar *path, SoupSession *session);
GdkPixbuf *mesh_cape_cache_get (MeshCapeCache *cache, const gchar *id);
gboolean mesh_cape_cache_put (MeshCapeCache *cache, const gchar *id, GBytes *png, GError **error);
gboolean mesh_cape_cache_save (MeshCapeCache *cache, GError **error);
void mesh_cape_cache_request (MeshCapeCache *cache, const gchar *id, const gchar *url);
