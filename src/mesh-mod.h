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

#include "mesh-mod-details.h"
#include <gio/gio.h>

G_BEGIN_DECLS

#define MESH_TYPE_MOD (mesh_mod_get_type ())
G_DECLARE_FINAL_TYPE (MeshMod, mesh_mod, MESH, MOD, GObject)

typedef enum
{
  MESH_MOD_ZIP,
  MESH_MOD_FILE,
  MESH_MOD_DIRECTORY,
  MESH_MOD_LITEMOD
} MeshModKind;

MeshMod *mesh_mod_open (const gchar *path, GError **error);
const gchar *mesh_mod_path (MeshMod *mod);
const gchar *mesh_mod_id (MeshMod *mod);
const gchar *mesh_mod_name (MeshMod *mod);
MeshModKind mesh_mod_kind (MeshMod *mod);
gboolean mesh_mod_enabled (MeshMod *mod);
gint64 mesh_mod_modified (MeshMod *mod);
const MeshModDetails *mesh_mod_details (MeshMod *mod);
void mesh_mod_set_details (MeshMod *mod, MeshModDetails *details);
gboolean mesh_mod_set_enabled (MeshMod *mod, gboolean enabled, GError **error);
gboolean mesh_mod_delete (MeshMod *mod, GError **error);

G_END_DECLS
