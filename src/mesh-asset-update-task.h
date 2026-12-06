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
