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
#include "mesh-base-entity.h"
#include "mesh-base-version.h"
#include "mesh-version-file.h"

#define MESH_TYPE_META_VERSION (mesh_meta_version_get_type ())
G_DECLARE_FINAL_TYPE (MeshMetaVersion, mesh_meta_version, MESH, META_VERSION, MeshBaseVersion)

MeshMetaVersion *mesh_meta_version_new (MeshMetaSource *source, MeshMetaEntity *parent, const gchar *uid, const gchar *version);
MeshMetaEntity *mesh_meta_version_entity (MeshMetaVersion *version);
const gchar *mesh_meta_version_uid (MeshMetaVersion *version);
gint64 mesh_meta_version_released (MeshMetaVersion *version);
gboolean mesh_meta_version_recommended (MeshMetaVersion *version);
gboolean mesh_meta_version_volatile (MeshMetaVersion *version);
GPtrArray *mesh_meta_version_requires (MeshMetaVersion *version);
GPtrArray *mesh_meta_version_conflicts (MeshMetaVersion *version);
MeshVersionFile *mesh_meta_version_file (MeshMetaVersion *version);
void mesh_meta_version_apply_listing (MeshMetaVersion *version, const MeshMetaVersionInfo *info);
