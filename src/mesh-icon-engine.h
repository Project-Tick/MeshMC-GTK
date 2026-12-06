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

#define MESH_TYPE_FILE_ICON (mesh_file_icon_get_type ())
G_DECLARE_FINAL_TYPE (MeshFileIcon, mesh_file_icon, MESH, FILE_ICON, GObject)

MeshFileIcon *mesh_file_icon_new (const gchar *path);
MeshFileIcon *mesh_file_icon_new_resource (const gchar *path);
/* Raster sources are decoded to at most 512 px. Scalable sources use the requested box. */
GdkPixbuf *mesh_file_icon_pixels (MeshFileIcon *icon, gint width, gint height);
GdkPixbuf *mesh_icon_fit_pixels (GdkPixbuf *image, gint width, gint height);
GdkPixbuf *mesh_icon_texture_pixels (GdkTexture *texture);
GdkPaintable *mesh_icon_fitted (GdkPaintable *source, gint scale, gint width, gint height);
