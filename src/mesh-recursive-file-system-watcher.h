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

#include "mesh-file-system.h"

G_BEGIN_DECLS

#define MESH_TYPE_FILE_WATCHER (mesh_file_watcher_get_type ())
G_DECLARE_FINAL_TYPE (MeshFileWatcher, mesh_file_watcher, MESH, FILE_WATCHER, GObject)

MeshFileWatcher *mesh_file_watcher_new (void);
void mesh_file_watcher_set_root (MeshFileWatcher *watcher, GFile *root);
GFile *mesh_file_watcher_get_root (MeshFileWatcher *watcher);
void mesh_file_watcher_set_watch_files (MeshFileWatcher *watcher, gboolean watch_files);
void mesh_file_watcher_set_filter (MeshFileWatcher *watcher, MeshPathFilter match, gpointer data, GDestroyNotify destroy);
GPtrArray *mesh_file_watcher_get_files (MeshFileWatcher *watcher);
void mesh_file_watcher_set_enabled (MeshFileWatcher *watcher, gboolean enabled);

G_END_DECLS
