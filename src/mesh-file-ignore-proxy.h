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

#include <gtk/gtk.h>

G_BEGIN_DECLS

#define MESH_TYPE_FILE_IGNORE (mesh_file_ignore_get_type ())
G_DECLARE_FINAL_TYPE (MeshFileIgnore, mesh_file_ignore, MESH, FILE_IGNORE, GObject)

#define MESH_TYPE_EXPORT_FILE (mesh_export_file_get_type ())
G_DECLARE_FINAL_TYPE (MeshExportFile, mesh_export_file, MESH, EXPORT_FILE, GObject)

typedef enum
{
  MESH_EXPORT_EXCLUDED,
  MESH_EXPORT_PARTIAL,
  MESH_EXPORT_INCLUDED
} MeshExportState;

MeshFileIgnore *mesh_file_ignore_new (const gchar *root);
void mesh_file_ignore_set_ignored (MeshFileIgnore *filter, const gchar *const *names, const gchar *const *suffixes, const gchar *const *paths);
void mesh_file_ignore_set_blocked (MeshFileIgnore *filter, const gchar *const *paths);
GPtrArray *mesh_file_ignore_get_blocked (MeshFileIgnore *filter);
gboolean mesh_file_ignore_path (const gchar *relative, gpointer filter);
MeshExportState mesh_file_ignore_state (MeshFileIgnore *filter, const gchar *relative);
gboolean mesh_file_ignore_set_state (MeshFileIgnore *filter, const gchar *relative, MeshExportState state, GError **error);
gboolean mesh_file_ignore_should_expand (MeshFileIgnore *filter, const gchar *relative);
gboolean mesh_file_ignore_load (MeshFileIgnore *filter, const gchar *path, GError **error);
gboolean mesh_file_ignore_save (MeshFileIgnore *filter, const gchar *path, GError **error);

/* A newly owned GTK tree. The filter emits "changed" after selection edits. */
GtkTreeListModel *mesh_file_ignore_tree_model_at (MeshFileIgnore *filter, const gchar *relative, gboolean sort_by_size, gboolean ascending);
GtkTreeListModel *mesh_file_ignore_tree_model (MeshFileIgnore *filter, gboolean sort_by_size, gboolean ascending);
const gchar *mesh_export_file_path (MeshExportFile *file);
GFileInfo *mesh_export_file_info (MeshExportFile *file);

G_END_DECLS
