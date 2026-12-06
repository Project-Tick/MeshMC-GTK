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
#include "mesh-settings-object.h"
#include "mesh-skin-types.h"

#define MESH_TYPE_SKINS_MODEL (mesh_skins_model_get_type ())
G_DECLARE_FINAL_TYPE (MeshSkinsModel, mesh_skins_model, MESH, SKINS_MODEL, GObject)

MeshSkinsModel *mesh_skins_model_new (const gchar *directory, MeshSettings *settings, GError **error);
GListModel *mesh_skins_model_items (MeshSkinsModel *model);
const gchar *mesh_skins_model_directory (MeshSkinsModel *model);
gboolean mesh_skins_model_set_directory (MeshSkinsModel *model, const gchar *directory, GError **error);
gboolean mesh_skins_model_reload (MeshSkinsModel *model, GError **error);
gboolean mesh_skins_model_watch (MeshSkinsModel *model, GError **error);
void mesh_skins_model_stop_watching (MeshSkinsModel *model);
MeshSkinEntry *mesh_skins_model_find (MeshSkinsModel *model, const gchar *name);
MeshSkinEntry *mesh_skins_model_find_texture (MeshSkinsModel *model, const gchar *id);
MeshSkinEntry *mesh_skins_model_install_file (MeshSkinsModel *model, const gchar *file, GError **error);
MeshSkinEntry *mesh_skins_model_install (MeshSkinsModel *model, GBytes *bytes, const gchar *name, GError **error);
gboolean mesh_skins_model_delete (MeshSkinsModel *model, const gchar *name, GError **error);
