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

#include "mesh-mod-metadata-index.h"
#include "mesh-mod.h"

G_BEGIN_DECLS

#define MESH_TYPE_MOD_FOLDER (mesh_mod_folder_get_type ())
G_DECLARE_FINAL_TYPE (MeshModFolder, mesh_mod_folder, MESH, MOD_FOLDER, GObject)

typedef enum
{
  MESH_MOD_FOLDER_MODS,
  MESH_MOD_FOLDER_RESOURCES,
  MESH_MOD_FOLDER_TEXTURES,
  MESH_MOD_FOLDER_SHADERS,
  MESH_MOD_FOLDER_DATAPACKS
} MeshModFolderKind;

MeshModFolder *mesh_mod_folder_new (const gchar *directory, MeshModFolderKind kind);
const gchar *mesh_mod_folder_directory (MeshModFolder *folder);
GListModel *mesh_mod_folder_model (MeshModFolder *folder);
MeshModMetadataIndex *mesh_mod_folder_metadata (MeshModFolder *folder);
gboolean mesh_mod_folder_reload (MeshModFolder *folder, GError **error);
void mesh_mod_folder_reload_async (MeshModFolder *folder, GCancellable *cancellable, GAsyncReadyCallback callback, gpointer data);
gboolean mesh_mod_folder_reload_finish (MeshModFolder *folder, GAsyncResult *result, GError **error);
gboolean mesh_mod_folder_watch (MeshModFolder *folder, gboolean enabled, GError **error);
void mesh_mod_folder_set_read_only (MeshModFolder *folder, gboolean read_only);
gboolean mesh_mod_folder_is_read_only (MeshModFolder *folder);

gboolean mesh_mod_folder_install (MeshModFolder *folder, const gchar *path, GError **error);
gboolean mesh_mod_folder_set_enabled (MeshModFolder *folder, guint position, gboolean enabled, GError **error);
gboolean mesh_mod_folder_delete (MeshModFolder *folder, guint position, GError **error);
gboolean mesh_mod_folder_import_files (MeshModFolder *folder, GSList *files, GError **error);

G_END_DECLS
