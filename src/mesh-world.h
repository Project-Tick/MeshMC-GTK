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

#include <gio/gio.h>

G_BEGIN_DECLS

#define MESH_TYPE_WORLD (mesh_world_get_type ())
G_DECLARE_FINAL_TYPE (MeshWorld, mesh_world, MESH, WORLD, GObject)

typedef enum
{
  MESH_GAME_MODE_UNKNOWN = -1,
  MESH_GAME_MODE_SURVIVAL,
  MESH_GAME_MODE_CREATIVE,
  MESH_GAME_MODE_ADVENTURE,
  MESH_GAME_MODE_SPECTATOR
} MeshGameMode;

MeshWorld *mesh_world_open (const gchar *path, GError **error);
const gchar *mesh_world_path (MeshWorld *world);
const gchar *mesh_world_folder (MeshWorld *world);
const gchar *mesh_world_name (MeshWorld *world);
const gchar *mesh_world_icon (MeshWorld *world);
GDateTime *mesh_world_last_played (MeshWorld *world);
gint64 mesh_world_seed (MeshWorld *world);
gboolean mesh_world_day_count (MeshWorld *world, gint64 *days);
MeshGameMode mesh_world_game_mode (MeshWorld *world);
gchar *mesh_world_game_mode_label (MeshWorld *world);
gboolean mesh_world_is_directory (MeshWorld *world);

gboolean mesh_world_delete (MeshWorld *world, GError **error);
gboolean mesh_world_reset_icon (MeshWorld *world, GError **error);
gboolean mesh_world_rename (MeshWorld *world, const gchar *name, GError **error);
MeshWorld *mesh_world_install (MeshWorld *world, const gchar *directory, const gchar *name, GError **error);
gboolean mesh_world_replace (MeshWorld *world, MeshWorld *replacement, GError **error);

G_END_DECLS
