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

#include "mesh-index.h"
#include "mesh-launch-profile.h"

G_BEGIN_DECLS

#define MESH_TYPE_COMPONENT (mesh_component_get_type ())
G_DECLARE_FINAL_TYPE (MeshComponent, mesh_component, MESH, COMPONENT, GObject)

MeshComponent *mesh_component_new (const gchar *uid, const gchar *version, gboolean important, gboolean dependency_only);
MeshComponent *mesh_component_read (JsonObject *object, GError **error);
MeshComponent *mesh_component_copy (MeshComponent *component);
JsonObject *mesh_component_write (MeshComponent *component);

const gchar *mesh_component_uid (MeshComponent *component);
const gchar *mesh_component_version (MeshComponent *component);
const gchar *mesh_component_name (MeshComponent *component);
const gchar *mesh_component_requested_version (MeshComponent *component);
gboolean mesh_component_enabled (MeshComponent *component);
gboolean mesh_component_important (MeshComponent *component);
gboolean mesh_component_dependency_only (MeshComponent *component);
gboolean mesh_component_volatile (MeshComponent *component);
gboolean mesh_component_custom (MeshComponent *component);
GPtrArray *mesh_component_requires (MeshComponent *component);
GPtrArray *mesh_component_conflicts (MeshComponent *component);
MeshVersionFile *mesh_component_patch (MeshComponent *component);

void mesh_component_set_requested_version (MeshComponent *component, const gchar *version);
void mesh_component_set_enabled (MeshComponent *component, gboolean enabled);
void mesh_component_set_important (MeshComponent *component, gboolean important);
void mesh_component_set_dependency_only (MeshComponent *component, gboolean dependency_only);
void mesh_component_set_patch (MeshComponent *component, MeshVersionFile *patch, gboolean custom);

G_END_DECLS
