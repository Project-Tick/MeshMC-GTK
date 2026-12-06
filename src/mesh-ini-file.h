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

/* Tables own UTF-8 setting names and values. MeshMC INI files have no section headers. */
GHashTable *mesh_ini_new (void);
GHashTable *mesh_ini_parse (GBytes *bytes, GError **error);
GHashTable *mesh_ini_read (const gchar *path, GError **error);
gboolean mesh_ini_write (GHashTable *values, const gchar *path, GError **error);
gchar *mesh_ini_escape (const gchar *text);
gchar *mesh_ini_unescape (const gchar *text);

G_END_DECLS
