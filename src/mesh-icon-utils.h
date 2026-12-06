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

void mesh_icon_resources_ensure (void);
gchar *mesh_icon_find_best (const gchar *folder, const gchar *key);
gint mesh_icon_extension_rank (const gchar *filename);
GtkFileFilter *mesh_icon_file_filter (void);
GdkPaintable *mesh_icon_from_file (const gchar *path);
GdkTexture *mesh_icon_texture_from_bytes (GBytes *bytes, GError **error);
gboolean mesh_icon_save_square (GdkPaintable *icon, const gchar *path, const gchar *format, GError **error);
