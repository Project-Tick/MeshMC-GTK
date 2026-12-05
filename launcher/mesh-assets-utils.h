#pragma once

#include "mesh-json.h"

#ifdef MESH_MINECRAFT_HTTP
#include "mesh-download.h"
#endif

G_BEGIN_DECLS

typedef struct _MeshAssetsIndex MeshAssetsIndex;

MeshAssetsIndex *mesh_assets_index_parse (GBytes *bytes, GError **error);
MeshAssetsIndex *mesh_assets_index_read (const gchar *root, const gchar *id, GError **error);
void mesh_assets_index_free (MeshAssetsIndex *index);
gchar *mesh_assets_index_path (const gchar *root, const gchar *id, GError **error);
gchar *mesh_assets_game_path (const MeshAssetsIndex *index, const gchar *root, const gchar *id, const gchar *resources);
gboolean mesh_assets_reconstruct (const MeshAssetsIndex *index, const gchar *root, const gchar *id, const gchar *resources, GCancellable *cancellable, GError **error);

#ifdef MESH_MINECRAFT_HTTP
GPtrArray *mesh_assets_downloads (const MeshAssetsIndex *index, const gchar *root, const gchar *repository, SoupSession *session);
#endif

G_DEFINE_AUTOPTR_CLEANUP_FUNC (MeshAssetsIndex, mesh_assets_index_free)

G_END_DECLS
