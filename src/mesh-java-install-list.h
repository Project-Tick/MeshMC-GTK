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

#include "mesh-base-version-list.h"
#include "mesh-java-checker-job.h"
#include "mesh-java-install.h"
#include "mesh-settings-object.h"

#define MESH_TYPE_JAVA_INSTALL_LIST (mesh_java_install_list_get_type ())
G_DECLARE_FINAL_TYPE (MeshJavaInstallList, mesh_java_install_list, MESH, JAVA_INSTALL_LIST, MeshVersionList)

/* Emits progress (finished, total) as probes complete. Loading again refreshes the model. */
MeshJavaInstallList *mesh_java_install_list_new (MeshSettings *settings, const gchar *checker_jar, const gchar *launcher_binary_directory);
MeshVersionProxy *mesh_java_install_list_proxy (MeshJavaInstallList *list);
