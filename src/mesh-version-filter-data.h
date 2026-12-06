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

G_BEGIN_DECLS

typedef struct
{
  const gchar *filename;
  const gchar *checksum;
} MeshFmlLibrary;

typedef enum
{
  MESH_MINECRAFT_LEGACY_CUTOFF,
  MESH_MINECRAFT_JAVA_8,
  MESH_MINECRAFT_JAVA_16,
  MESH_MINECRAFT_JAVA_17,
  MESH_MINECRAFT_JAVA_21,
  MESH_MINECRAFT_JAVA_25,
  MESH_MINECRAFT_QUICK_PLAY,
  MESH_MINECRAFT_LITELOADER_END,
  MESH_MINECRAFT_FABRIC_START,
  MESH_MINECRAFT_NEOFORGE_START
} MeshMinecraftVersionDate;

const MeshFmlLibrary *mesh_minecraft_fml_libraries (const gchar *version, gsize *count);
gboolean mesh_minecraft_uses_forge_installer (const gchar *version);
gboolean mesh_minecraft_is_lwjgl_library (const MeshGradleSpecifier *coordinate);
/* Returns an owned timestamp. */
GDateTime *mesh_minecraft_version_date (MeshMinecraftVersionDate date);

G_END_DECLS
