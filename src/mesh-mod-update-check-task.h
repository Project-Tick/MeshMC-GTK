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

#include "mesh-content-provider-model.h"
#include "mesh-task.h"

G_BEGIN_DECLS

#define MESH_TYPE_MOD_UPDATE_CHECK (mesh_mod_update_check_get_type ())
G_DECLARE_FINAL_TYPE (MeshModUpdateCheck, mesh_mod_update_check, MESH, MOD_UPDATE_CHECK, MeshTask)

MeshModUpdateCheck *mesh_mod_update_check_new (SoupSession *session, MeshModMetadataIndex *index, MeshContentType type, const gchar *game_version, const gchar *loader);
/* Borrowed download plan. Completed checks remain available after cancellation. */
const GPtrArray *mesh_mod_update_check_results (MeshModUpdateCheck *check);

G_END_DECLS
