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

typedef struct
{
  gchar *uid;
  gchar *equals;
  gchar *suggests;
} MeshMetaRequirement;

typedef struct
{
  gchar *uid;
  gchar *name;
  gchar *sha256;
} MeshMetaPackageInfo;

typedef struct
{
  gchar *version;
  gchar *type;
  gchar *sha256;
  gint64 released;
  gboolean recommended;
  gboolean volatile_version;
  GPtrArray *
    requires;
  GPtrArray *conflicts;
} MeshMetaVersionInfo;

gboolean mesh_meta_json_format_valid (JsonObject *object, gboolean required, GError **error);
gboolean mesh_meta_valid_segment (const gchar *name);
GPtrArray *mesh_meta_json_requirements (JsonObject *object, const gchar *key, GError **error);
void mesh_meta_json_write_requirements (JsonObject *object, const gchar *key, GPtrArray *requirements);
GPtrArray *mesh_meta_json_packages (JsonObject *root, GError **error);
GPtrArray *mesh_meta_json_versions (JsonObject *root, GError **error);
MeshMetaVersionInfo *mesh_meta_json_version (JsonObject *object, gboolean listed, GError **error);
void mesh_meta_version_info_free (MeshMetaVersionInfo *info);
G_DEFINE_AUTOPTR_CLEANUP_FUNC (MeshMetaVersionInfo, mesh_meta_version_info_free)
