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

#include "mesh-content-provider-model.h"
#include "mesh-task.h"

G_BEGIN_DECLS

#define MESH_TYPE_DEPENDENCY_RESOLVER (mesh_dependency_resolver_get_type ())
G_DECLARE_FINAL_TYPE (MeshDependencyResolver, mesh_dependency_resolver, MESH, DEPENDENCY_RESOLVER, MeshTask)

typedef struct
{
  MeshDownloadItem *download;
  gchar *project_id;
  gchar *name;
  MeshContentProvider provider;
  GPtrArray *required_by;
  gboolean required;
  gboolean maybe_installed;
} MeshResolvedDependency;

MeshDependencyResolver *mesh_dependency_resolver_new (GPtrArray *selected, MeshModMetadataIndex *installed, const gchar *game_version, const gchar *loader);
/* Borrowed MeshResolvedDependency rows. A missing download is unresolved. */
const GPtrArray *mesh_dependency_resolver_results (MeshDependencyResolver *resolver);

G_END_DECLS
