#pragma once

#include "mesh-mojang-download-info.h"
#include "mesh-task.h"

#ifdef MESH_MINECRAFT_HTTP
#include "mesh-download.h"

G_BEGIN_DECLS

#define MESH_TYPE_ASSET_UPDATE_TASK (mesh_asset_update_task_get_type ())
G_DECLARE_FINAL_TYPE (MeshAssetUpdateTask, mesh_asset_update_task, MESH, ASSET_UPDATE_TASK, MeshTask)

MeshTask *mesh_asset_update_task_new (const gchar *assets_root, const MeshMojangDownloadInfo *index, const gchar *object_repository, SoupSession *session, MeshHttpCache *cache);

G_END_DECLS
#endif
