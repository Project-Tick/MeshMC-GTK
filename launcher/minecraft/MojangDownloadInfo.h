#pragma once

#include <json-glib/json-glib.h>

G_BEGIN_DECLS

typedef struct _MeshMojangDownloadInfo MeshMojangDownloadInfo;

MeshMojangDownloadInfo *mesh_mojang_download_read (JsonObject *object, GError **error);
MeshMojangDownloadInfo *mesh_mojang_asset_index_read (JsonObject *object, GError **error);
MeshMojangDownloadInfo *mesh_mojang_asset_index_legacy (const gchar *id);
void mesh_mojang_download_free (MeshMojangDownloadInfo *info);

const gchar *mesh_mojang_download_uri (const MeshMojangDownloadInfo *info);
const gchar *mesh_mojang_download_sha1 (const MeshMojangDownloadInfo *info);
gint64 mesh_mojang_download_size (const MeshMojangDownloadInfo *info);
const gchar *mesh_mojang_asset_index_id (const MeshMojangDownloadInfo *info);
gint64 mesh_mojang_asset_index_total_size (const MeshMojangDownloadInfo *info);

G_DEFINE_AUTOPTR_CLEANUP_FUNC (MeshMojangDownloadInfo, mesh_mojang_download_free)

G_END_DECLS
