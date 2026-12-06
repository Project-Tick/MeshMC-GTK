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

#include "mesh-world.h"

G_BEGIN_DECLS

#define MESH_TYPE_WORLD_LIST (mesh_world_list_get_type ())
G_DECLARE_FINAL_TYPE (MeshWorldList, mesh_world_list, MESH, WORLD_LIST, GObject)

MeshWorldList *mesh_world_list_new (const gchar *directory, GError **error);
const gchar *mesh_world_list_directory (MeshWorldList *list);
GListModel *mesh_world_list_model (MeshWorldList *list);
gboolean mesh_world_list_reload (MeshWorldList *list, GError **error);
gboolean mesh_world_list_set_watching (MeshWorldList *list, gboolean enabled, GError **error);
MeshWorld *mesh_world_list_install (MeshWorldList *list, const gchar *path, const gchar *name, GError **error);
gboolean mesh_world_list_delete (MeshWorldList *list, guint first, guint count, GError **error);
gboolean mesh_world_list_reset_icon (MeshWorldList *list, guint index, GError **error);
gboolean mesh_world_list_import_files (MeshWorldList *list, GSList *files, GError **error);
GStrv mesh_world_list_export_uris (MeshWorldList *list, const guint *indices, guint count);

G_END_DECLS
