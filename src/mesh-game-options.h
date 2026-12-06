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

#define MESH_TYPE_GAME_OPTION (mesh_game_option_get_type ())
G_DECLARE_FINAL_TYPE (MeshGameOption, mesh_game_option, MESH, GAME_OPTION, GObject)

#define MESH_TYPE_GAME_OPTIONS (mesh_game_options_get_type ())
G_DECLARE_FINAL_TYPE (MeshGameOptions, mesh_game_options, MESH, GAME_OPTIONS, GObject)

const gchar *mesh_game_option_key (MeshGameOption *option);
const gchar *mesh_game_option_value (MeshGameOption *option);

MeshGameOptions *mesh_game_options_new (const gchar *path);
GListModel *mesh_game_options_model (MeshGameOptions *options);
gboolean mesh_game_options_is_loaded (MeshGameOptions *options);
gint mesh_game_options_version (MeshGameOptions *options);
gboolean mesh_game_options_reload (MeshGameOptions *options, GError **error);
gboolean mesh_game_options_save (MeshGameOptions *options, GError **error);

G_END_DECLS
