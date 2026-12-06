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

#include <gio/gio.h>

G_BEGIN_DECLS

typedef gboolean (*MeshPathFilter) (const gchar *relative_path, gpointer user_data);

GBytes *mesh_fs_read (const gchar *path, GError **error);
GBytes *mesh_fs_read_limited (GFile *file, gsize limit, GCancellable *cancel, GError **error);
gboolean mesh_fs_write (const gchar *path, GBytes *data, GError **error);
gboolean mesh_fs_touch (const gchar *path, GError **error);
gboolean mesh_fs_ensure_directory (const gchar *path, GError **error);
gboolean mesh_fs_ensure_parent (const gchar *path, GError **error);
gboolean mesh_fs_copy (const gchar *source, const gchar *destination, gboolean follow_links, MeshPathFilter exclude, gpointer user_data, GError **error);
gboolean mesh_fs_remove (const gchar *path, GError **error);

gchar *mesh_fs_combine (const gchar *left, const gchar *right);
gchar *mesh_fs_absolute (const gchar *path);
gchar *mesh_fs_path_inside (const gchar *directory, const gchar *relative);
gchar *mesh_fs_resolve_executable (const gchar *path);
gchar *mesh_fs_normalize (const gchar *path);
gchar *mesh_fs_clean_filename (const gchar *name, gunichar replacement);
gchar *mesh_fs_unique_directory_name (const gchar *name, const gchar *directory);
gboolean mesh_fs_java_path_problem (const gchar *path);
const gchar *mesh_fs_desktop_directory (void);
gboolean mesh_fs_create_shortcut (const gchar *directory, const gchar *target, const gchar *const *args, const gchar *name, const gchar *icon, GError **error);

G_END_DECLS
