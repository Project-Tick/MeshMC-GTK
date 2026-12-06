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

const gchar *mesh_java_binary_name (void);
gchar *mesh_java_managed_root (MeshSettings *settings);
gchar *mesh_java_find_launch_jar (const gchar *launcher_binary_directory, const gchar *name);
gchar *mesh_java_find_checker_jar (const gchar *launcher_binary_directory);
gchar **mesh_java_find_paths (const gchar *managed_root);
/* Returns a native path to a regular Java launcher. The tree is not traversed through symlinks. */
gchar *mesh_java_find_binary (const gchar *directory);
/* The caller owns the environment, suitable for g_subprocess_launcher_set_environ(). */
gchar **mesh_java_clean_environment (const gchar *launcher_binary_directory);
