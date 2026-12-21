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

#include "mesh-game-options.h"
#include "mesh-instance-list.h"
#include "mesh-mod-folder-model.h"
#include "mesh-pack-profile.h"
#include "mesh-world-list.h"

G_BEGIN_DECLS

#define MESH_TYPE_MINECRAFT_INSTANCE (mesh_minecraft_instance_get_type ())
G_DECLARE_FINAL_TYPE (MeshMinecraftInstance, mesh_minecraft_instance, MESH, MINECRAFT_INSTANCE, MeshInstance)

typedef enum
{
  MESH_MINECRAFT_ASSETS,
  MESH_MINECRAFT_SHARED_LIBRARIES,
  MESH_MINECRAFT_LOCAL_LIBRARIES,
  MESH_MINECRAFT_JAR_MODS,
  MESH_MINECRAFT_NATIVES,
  MESH_MINECRAFT_BIN,
  MESH_MINECRAFT_RESOURCES,
  MESH_MINECRAFT_FML_LIBRARIES,
  MESH_MINECRAFT_SAVES,
  MESH_MINECRAFT_CORE_MODS,
  MESH_MINECRAFT_RESOURCE_PACKS,
  MESH_MINECRAFT_TEXTURE_PACKS,
  MESH_MINECRAFT_SHADER_PACKS,
  MESH_MINECRAFT_DATA_PACKS,
  MESH_MINECRAFT_MODS,
  MESH_MINECRAFT_PATH_COUNT
} MeshMinecraftPath;

/* Its data is owned by the receiving MeshInstanceList. Pass NULL for the standard metadata mirrors. */
MeshInstanceProvider mesh_minecraft_instance_provider (const gchar *data_directory, const gchar *const *metadata_mirrors);
MeshPackProfile *mesh_minecraft_instance_profile (MeshMinecraftInstance *instance);
MeshLaunchProfile *mesh_minecraft_instance_build_profile (MeshMinecraftInstance *instance, GError **error);
MeshOpSys mesh_minecraft_instance_rule_system (MeshMinecraftInstance *instance);
gchar *mesh_minecraft_instance_default_java (MeshMinecraftInstance *instance);
gchar *mesh_minecraft_instance_java_directory (MeshMinecraftInstance *instance);
guint mesh_minecraft_instance_java_bits (MeshMinecraftInstance *instance);
const gchar *mesh_minecraft_instance_path (MeshMinecraftInstance *instance, MeshMinecraftPath path);
MeshWorldList *mesh_minecraft_instance_worlds (MeshMinecraftInstance *instance, GError **error);
MeshModFolder *mesh_minecraft_instance_mods (MeshMinecraftInstance *instance, MeshMinecraftPath kind);
MeshGameOptions *mesh_minecraft_instance_options (MeshMinecraftInstance *instance);
gboolean mesh_minecraft_instance_supports_demo (MeshMinecraftInstance *instance);
enum
{
  MESH_GAME_WINDOW_MIN_SIZE = 64,
  MESH_GAME_WINDOW_MAX_SIZE = 65536,
};
gint mesh_minecraft_window_dimension (gint64 value, gboolean width);
gchar **mesh_minecraft_instance_java_arguments (MeshMinecraftInstance *instance);

#ifdef MESH_MINECRAFT_HTTP
MeshInstanceProvider mesh_minecraft_instance_provider_shared (const gchar *directory, MeshMetaIndex *index, SoupSession *session, MeshHttpCache *cache);
SoupSession *mesh_minecraft_instance_session (MeshMinecraftInstance *instance);
MeshHttpCache *mesh_minecraft_instance_cache (MeshMinecraftInstance *instance);
#endif

G_END_DECLS
