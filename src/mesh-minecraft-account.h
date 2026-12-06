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

#include "mesh-account-data.h"
#include "mesh-auth-session.h"
#include "mesh-cape-cache.h"

G_BEGIN_DECLS

#define MESH_TYPE_MINECRAFT_ACCOUNT (mesh_minecraft_account_get_type ())
G_DECLARE_FINAL_TYPE (MeshMinecraftAccount, mesh_minecraft_account, MESH, MINECRAFT_ACCOUNT, GObject)

MeshMinecraftAccount *mesh_minecraft_account_new (void);
MeshMinecraftAccount *mesh_minecraft_account_read (JsonObject *record, GError **error);
JsonObject *mesh_minecraft_account_write (MeshMinecraftAccount *account);
gboolean mesh_minecraft_account_set_data (MeshMinecraftAccount *account, JsonObject *record, GError **error);
const gchar *mesh_minecraft_account_id (MeshMinecraftAccount *account);
const gchar *mesh_minecraft_account_profile_name (MeshMinecraftAccount *account);
const gchar *mesh_minecraft_account_xid (MeshMinecraftAccount *account);
const gchar *mesh_minecraft_account_gamertag (MeshMinecraftAccount *account);
GBytes *mesh_minecraft_account_skin (MeshMinecraftAccount *account);
MeshSkinModel mesh_minecraft_account_skin_model (MeshMinecraftAccount *account);
const gchar *mesh_minecraft_account_cape (MeshMinecraftAccount *account);
void mesh_minecraft_account_cache_capes (MeshMinecraftAccount *account, MeshCapeCache *cache);
GdkPixbuf *mesh_minecraft_account_face (MeshMinecraftAccount *account);
MeshAccountState mesh_minecraft_account_state (MeshMinecraftAccount *account);
void mesh_minecraft_account_set_state (MeshMinecraftAccount *account, MeshAccountState state);
gboolean mesh_minecraft_account_should_refresh (MeshMinecraftAccount *account);
gboolean mesh_minecraft_account_is_in_use (MeshMinecraftAccount *account);
void mesh_minecraft_account_change_use (MeshMinecraftAccount *account, gboolean in_use);
MeshAuthSession *mesh_minecraft_account_session (MeshMinecraftAccount *account, gboolean online);
MeshMinecraftAccount *mesh_minecraft_account_from_session (MeshAuthSession *session);

G_END_DECLS
