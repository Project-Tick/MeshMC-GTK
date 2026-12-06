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

#include "mesh-json-format.h"
#include "mesh-library.h"

G_BEGIN_DECLS

typedef struct _MeshVersionFile MeshVersionFile;

typedef enum
{
  MESH_VERSION_LIBRARIES,
  MESH_VERSION_MAVEN_FILES,
  MESH_VERSION_JAR_MODS,
  MESH_VERSION_MODS,
  MESH_VERSION_LIBRARY_KIND_COUNT
} MeshVersionLibraryKind;

/* The document contains normalized launch fields and retains unknown keys.
 * Accessors return borrowed data unless a new reference is documented. */
MeshVersionFile *mesh_version_file_new (JsonObject *document, GPtrArray *requires, GPtrArray *conflicts, GPtrArray *warnings, GError **error);
MeshVersionFile *mesh_version_file_ref (MeshVersionFile *file);
void mesh_version_file_unref (MeshVersionFile *file);
JsonObject *mesh_version_file_document (MeshVersionFile *file);
const gchar *mesh_version_file_string (MeshVersionFile *file, const gchar *key);
GPtrArray *mesh_version_file_requires (MeshVersionFile *file);
GPtrArray *mesh_version_file_conflicts (MeshVersionFile *file);
GPtrArray *mesh_version_file_warnings (MeshVersionFile *file);
const GPtrArray *mesh_version_file_libraries (MeshVersionFile *file, MeshVersionLibraryKind kind);
MeshLibrary *mesh_version_file_main_jar (MeshVersionFile *file);
const MeshMojangDownloadInfo *mesh_version_file_asset_index (MeshVersionFile *file);
const MeshMojangDownloadInfo *mesh_version_file_download (MeshVersionFile *file, const gchar *key);
GDateTime *mesh_version_file_time (MeshVersionFile *file, const gchar *key);

G_DEFINE_AUTOPTR_CLEANUP_FUNC (MeshVersionFile, mesh_version_file_unref)

G_END_DECLS
