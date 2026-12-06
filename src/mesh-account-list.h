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

#include "mesh-minecraft-account.h"
#ifdef MESH_MINECRAFT_HTTP
#include "mesh-account-task.h"
#endif

G_BEGIN_DECLS

#define MESH_TYPE_ACCOUNT_LIST (mesh_account_list_get_type ())
G_DECLARE_FINAL_TYPE (MeshAccountList, mesh_account_list, MESH, ACCOUNT_LIST, GObject)

MeshAccountList *mesh_account_list_new (const gchar *path, gboolean autosave);
GListModel *mesh_account_list_model (MeshAccountList *list);
gboolean mesh_account_list_load (MeshAccountList *list, GError **error);
gboolean mesh_account_list_save (MeshAccountList *list, GError **error);
MeshMinecraftAccount *mesh_account_list_default (MeshAccountList *list);
gboolean mesh_account_list_set_default (MeshAccountList *list, MeshMinecraftAccount *account, GError **error);
MeshMinecraftAccount *mesh_account_list_add (MeshAccountList *list, MeshMinecraftAccount *account, GError **error);
gboolean mesh_account_list_remove (MeshAccountList *list, MeshMinecraftAccount *account, GError **error);
MeshMinecraftAccount *mesh_account_list_find_profile (MeshAccountList *list, const gchar *name);
MeshMinecraftAccount *mesh_account_list_find_id (MeshAccountList *list, const gchar *id);
MeshMinecraftAccount *mesh_account_list_find_xid (MeshAccountList *list, const gchar *xid);

#ifdef MESH_MINECRAFT_HTTP
void mesh_account_list_enable_refresh (MeshAccountList *list, SoupSession *session, const gchar *client_id);
void mesh_account_list_request_refresh (MeshAccountList *list, MeshMinecraftAccount *account);
#endif

G_END_DECLS
