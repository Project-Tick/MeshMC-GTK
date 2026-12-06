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
#include "mesh-content-api.h"
#include "mesh-json.h"
G_BEGIN_DECLS
typedef enum
{
  MESH_PACK_UNKNOWN,
  MESH_PACK_RELEASE,
  MESH_PACK_BETA,
  MESH_PACK_ALPHA
} MeshPackRelease;
typedef struct
{
  gchar *id;
  gchar *name;
  gchar *version;
  gchar **minecraft;
  gchar *uri;
  gchar *filename;
  gchar *changelog;
  MeshPackRelease release;
  gboolean changelog_loaded;
} MeshManagedPackVersion;
GPtrArray *mesh_managed_pack_versions_parse (MeshContentProvider provider, GBytes *bytes, GError **error);
gchar *mesh_managed_pack_changelog_parse (GBytes *bytes, GError **error);
gchar *mesh_managed_pack_version_label (const MeshManagedPackVersion *version);
gint mesh_managed_pack_version_find (const GPtrArray *versions, const gchar *value, gboolean by_name);
G_END_DECLS
