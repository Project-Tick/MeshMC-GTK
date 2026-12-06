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
#include <json-glib/json-glib.h>

#include "mesh-cape-cache.h"

#define MESH_TYPE_CAPE_ENTRY (mesh_cape_entry_get_type ())
G_DECLARE_FINAL_TYPE (MeshCapeEntry, mesh_cape_entry, MESH, CAPE_ENTRY, GObject)
#define MESH_TYPE_CAPES_MODEL (mesh_capes_model_get_type ())
G_DECLARE_FINAL_TYPE (MeshCapesModel, mesh_capes_model, MESH, CAPES_MODEL, GObject)

MeshCapesModel *mesh_capes_model_new (MeshCapeCache *cache);
GListModel *mesh_capes_model_items (MeshCapesModel *model);
const gchar *mesh_cape_entry_id (MeshCapeEntry *entry);
const gchar *mesh_cape_entry_name (MeshCapeEntry *entry);
GdkTexture *mesh_cape_entry_preview (MeshCapeEntry *entry);
/* Reads the profile's existing capes array (id, alias, URL and optional base64 PNG). */
void mesh_capes_model_set_profile (MeshCapesModel *model, JsonArray *capes);
