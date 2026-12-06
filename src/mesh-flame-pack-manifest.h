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
#include "mesh-mod-download-types.h"
#include "mesh-pack-contents.h"
G_BEGIN_DECLS
typedef struct
{
  gchar *project;
  gchar *file;
  gboolean required;
} MeshFlameManifestFile;
typedef struct
{
  gchar *name;
  gchar *version;
  gchar *author;
  gchar *overrides;
  GHashTable *components;
  GPtrArray *files;
} MeshFlameManifest;
MeshFlameManifest *mesh_flame_manifest_parse (GBytes *bytes, GError **error);
void mesh_flame_manifest_free (MeshFlameManifest *manifest);
G_DEFINE_AUTOPTR_CLEANUP_FUNC (MeshFlameManifest, mesh_flame_manifest_free)
MeshInstanceTask *mesh_flame_pack_install_new (const gchar *archive, const gchar *project_id, const gchar *version_id, gboolean include_optional, gboolean allow_shipped, gboolean allow_external, const gchar *manual_downloads);
G_END_DECLS
