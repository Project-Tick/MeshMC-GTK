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
