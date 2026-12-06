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
#include "mesh-base-version-list.h"
#include "mesh-version-proxy-model.h"
#include "mesh-version.h"

#define MESH_TYPE_META_VERSION_LIST (mesh_meta_version_list_get_type ())
G_DECLARE_FINAL_TYPE (MeshMetaVersionList, mesh_meta_version_list, MESH, META_VERSION_LIST, MeshVersionList)

MeshMetaVersionList *mesh_meta_version_list_new (MeshMetaSource *source, MeshMetaEntity *parent, const gchar *uid);
MeshMetaEntity *mesh_meta_version_list_entity (MeshMetaVersionList *list);
const gchar *mesh_meta_version_list_uid (MeshMetaVersionList *list);
const gchar *mesh_meta_version_list_name (MeshMetaVersionList *list);
MeshMetaVersion *mesh_meta_version_list_get (MeshMetaVersionList *list, const gchar *version);
MeshVersionProxy *mesh_meta_version_list_proxy (MeshMetaVersionList *list);
void mesh_meta_version_list_set_package (MeshMetaVersionList *list, const gchar *name, const gchar *sha256);
