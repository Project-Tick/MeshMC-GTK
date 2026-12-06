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

#define MESH_TYPE_QUICK_PLAY_TARGET (mesh_quick_play_target_get_type ())
G_DECLARE_FINAL_TYPE (MeshQuickPlayTarget, mesh_quick_play_target, MESH, QUICK_PLAY_TARGET, GObject)
#define MESH_MINECRAFT_DEFAULT_PORT 25565

MeshQuickPlayTarget *mesh_quick_play_multiplayer (const gchar *address);
MeshQuickPlayTarget *mesh_quick_play_singleplayer (const gchar *world);
const gchar *mesh_quick_play_address (MeshQuickPlayTarget *target);
guint16 mesh_quick_play_port (MeshQuickPlayTarget *target);
const gchar *mesh_quick_play_world (MeshQuickPlayTarget *target);
void mesh_quick_play_set_address (MeshQuickPlayTarget *target, const gchar *address, guint16 port);
