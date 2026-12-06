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
#include "mesh-version-list.h"

#define MESH_TYPE_META_INDEX (mesh_meta_index_get_type ())
G_DECLARE_FINAL_TYPE (MeshMetaIndex, mesh_meta_index, MESH, META_INDEX, GObject)

MeshMetaIndex *mesh_meta_index_new (MeshMetaSource *source);
MeshMetaEntity *mesh_meta_index_entity (MeshMetaIndex *index);
GListModel *mesh_meta_index_packages (MeshMetaIndex *index);
gboolean mesh_meta_index_has_uid (MeshMetaIndex *index, const gchar *uid);
/* Lookup creates unloaded models that keep their identity when metadata arrives. */
MeshMetaVersionList *mesh_meta_index_get (MeshMetaIndex *index, const gchar *uid);
MeshMetaVersion *mesh_meta_index_get_version (MeshMetaIndex *index, const gchar *uid, const gchar *version);
