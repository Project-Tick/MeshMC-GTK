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

#define MESH_TYPE_ICON (mesh_icon_get_type ())
G_DECLARE_FINAL_TYPE (MeshIcon, mesh_icon, MESH, ICON, GObject)

MeshIcon *mesh_icon_new (const gchar *key, const gchar *name, GdkPaintable *builtin, const gchar *theme_key, GdkPaintable *custom, const gchar *path, const gchar *fingerprint);
const gchar *mesh_icon_key (MeshIcon *icon);
const gchar *mesh_icon_name (MeshIcon *icon);
const gchar *mesh_icon_path (MeshIcon *icon);
const gchar *mesh_icon_fingerprint (MeshIcon *icon);
gboolean mesh_icon_is_builtin (MeshIcon *icon);
GdkPaintable *mesh_icon_paintable (MeshIcon *icon, GtkIconTheme *theme, gint size, gint scale);
