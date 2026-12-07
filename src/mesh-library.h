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

#include "mesh-gradle-specifier.h"
#include "mesh-mojang-download-info.h"
#include "mesh-opsys.h"

#ifdef MESH_MINECRAFT_HTTP
#include "mesh-download.h"
#endif

G_BEGIN_DECLS

typedef struct _MeshLibrary MeshLibrary;

typedef struct
{
  const gchar *repository_path;
  const gchar *path;
  const gchar *uri;
  const gchar *sha1;
  gint64 size;
  guint architecture_bits;
} MeshLibraryFile;

MeshLibrary *mesh_library_read (JsonObject *object, GPtrArray *warnings, GError **error);
MeshLibrary *mesh_library_ref (MeshLibrary *library);
void mesh_library_unref (MeshLibrary *library);
const MeshGradleSpecifier *mesh_library_coordinate (const MeshLibrary *library);
const GPtrArray *mesh_library_extract_excludes (const MeshLibrary *library);
gchar *mesh_library_display_name (const MeshLibrary *library, MeshOpSys system);
gboolean mesh_library_is_active (const MeshLibrary *library, MeshOpSys system);
gboolean mesh_library_is_native (const MeshLibrary *library);
gboolean mesh_library_is_local (const MeshLibrary *library);
gboolean mesh_library_is_always_stale (const MeshLibrary *library);

/* Each record and its strings are owned by the returned array.
 * A native template yields one entry for each supported Java bitness. */
GPtrArray *mesh_library_files (const MeshLibrary *library, MeshOpSys system, const gchar *library_directory, const gchar *override_directory);

#ifdef MESH_MINECRAFT_HTTP
/* Appends owned actions and paths for artifacts without a file or download URL. */
void mesh_library_queue_downloads (const MeshLibrary *library, MeshOpSys system, guint java_bits, const gchar *library_directory, const gchar *override_directory, SoupSession *session, MeshHttpCache *cache, GPtrArray *actions, GPtrArray *missing_files);
#endif

G_DEFINE_AUTOPTR_CLEANUP_FUNC (MeshLibrary, mesh_library_unref)

G_END_DECLS
