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
