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

typedef struct
{
  gchar *uid;
  gchar *version_id;
  gchar *name;
  gchar *sha256;
  gchar *release_time;
  gboolean recommended;
} MeshJavaRuntimeIndexEntry;

typedef struct
{
  const gchar *uid;
  const gchar *name;
  const gchar *icon_name;
} MeshJavaProvider;

const gchar *mesh_java_runtime_os (void);
const MeshJavaProvider *mesh_java_runtime_providers (guint *count);
gchar *mesh_java_runtime_format_version (const MeshJavaRuntimeVersion *version);
MeshJavaRuntime *mesh_java_runtime_copy (const MeshJavaRuntime *runtime);
void mesh_java_runtime_free (MeshJavaRuntime *runtime);
void mesh_java_runtime_index_entry_free (MeshJavaRuntimeIndexEntry *entry);
GPtrArray *mesh_java_runtime_parse (JsonObject *object, GError **error);
GPtrArray *mesh_java_runtime_parse_index (JsonObject *object, const gchar *uid, GError **error);

G_DEFINE_AUTOPTR_CLEANUP_FUNC (MeshJavaRuntime, mesh_java_runtime_free)
G_DEFINE_AUTOPTR_CLEANUP_FUNC (MeshJavaRuntimeIndexEntry, mesh_java_runtime_index_entry_free)
