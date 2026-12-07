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

#define MESH_TYPE_THEME_MANAGER (mesh_theme_manager_get_type ())
G_DECLARE_FINAL_TYPE (MeshThemeManager, mesh_theme_manager, MESH, THEME_MANAGER, GObject)

MeshThemeManager *mesh_theme_manager_new (GdkDisplay *display);
MeshThemeManager *mesh_theme_manager_new_for_icon_theme (GtkIconTheme *theme);
GdkPaintable *mesh_theme_manager_lookup_icon (MeshThemeManager *manager, const gchar *name, gint size, gint scale);
GIcon *mesh_theme_manager_icon (MeshThemeManager *manager, const gchar *name);

G_END_DECLS
