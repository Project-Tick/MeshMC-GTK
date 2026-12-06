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

#include "mesh-base-version.h"
#include "mesh-java-version.h"
#include "mesh-version-proxy-model.h"

#define MESH_TYPE_JAVA_INSTALL (mesh_java_install_get_type ())
G_DECLARE_FINAL_TYPE (MeshJavaInstall, mesh_java_install, MESH, JAVA_INSTALL, MeshBaseVersion)

MeshJavaInstall *mesh_java_install_new (const gchar *path, const gchar *version, const gchar *architecture, const gchar *vendor);
const gchar *mesh_java_install_path (MeshJavaInstall *install);
const gchar *mesh_java_install_vendor (MeshJavaInstall *install);
const MeshJavaVersion *mesh_java_install_version (MeshJavaInstall *install);
void mesh_java_install_set_recommended (MeshJavaInstall *install, gboolean recommended);
GVariant *mesh_java_install_read_field (MeshBaseVersion *version, MeshVersionField field, gpointer data);
gint mesh_java_install_compare (MeshBaseVersion *left, MeshBaseVersion *right, gpointer data);
