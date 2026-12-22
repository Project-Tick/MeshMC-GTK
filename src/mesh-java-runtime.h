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

typedef struct
{
  gint major;
  gint minor;
  gint security;
  gint build;
  gint patch;
} MeshJavaRuntimeVersion;

typedef struct
{
  gchar *name;
  gchar *url;
  gchar *checksum_hash;
  gchar *checksum_type;
  gchar *download_type;
  gchar *package_type;
  gchar *release_time;
  gchar *runtime_os;
  gchar *vendor;
  MeshJavaRuntimeVersion version;
} MeshJavaRuntime;

#define MESH_JAVA_MOJANG_CATALOG "https://piston-meta.mojang.com/v1/products/java-runtime/2ec0cc96c44e5a76b9c8b7c39df7210883d12871/all.json"

typedef struct
{
  const gchar *runtime, *os, *arch, *zulu_suffix, *mojang;
} MeshJavaPlatform;

const MeshJavaPlatform *mesh_java_runtime_platform (void);
gchar *mesh_java_runtime_release_uri (const MeshJavaPlatform *platform, gboolean openj9, gint major, const gchar *image, guint page_size, guint page);
const gchar *mesh_java_runtime_os (void);
gchar *mesh_java_runtime_format_version (const MeshJavaRuntimeVersion *version);
MeshJavaRuntime *mesh_java_runtime_copy (const MeshJavaRuntime *runtime);
void mesh_java_runtime_free (MeshJavaRuntime *runtime);
GArray *mesh_java_runtime_parse_release_index (JsonNode *root, GError **error);
GPtrArray *mesh_java_runtime_parse_release_builds (JsonArray *releases, gint major, const gchar *os, const gchar *arch, gboolean openj9);
GPtrArray *mesh_java_runtime_parse_zulu (JsonNode *root, const gchar *archive_suffix, GError **error);
GPtrArray *mesh_java_runtime_parse_mojang (JsonNode *root, const gchar *platform, GError **error);
GPtrArray *mesh_java_runtime_parse_mojang_catalog (JsonNode *root, const gchar *platform, GError **error);
GArray *mesh_java_runtime_index_from_builds (const GPtrArray *builds);

G_DEFINE_AUTOPTR_CLEANUP_FUNC (MeshJavaRuntime, mesh_java_runtime_free)
