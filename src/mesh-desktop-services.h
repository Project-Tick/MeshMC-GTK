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

/* Launch an argv vector in the background. pid and working_directory are optional. */
gboolean mesh_desktop_run (const gchar *const *argv, const gchar *working_directory, gint64 *pid, GError **error);
gboolean mesh_desktop_open_with (const gchar *application, const gchar *path, const gchar *working_directory, gint64 *pid, GError **error);
gboolean mesh_desktop_open_file (const gchar *path, GError **error);
gboolean mesh_desktop_open_directory (const gchar *path, GError **error);
gboolean mesh_desktop_open_uri (const gchar *uri, GError **error);

G_END_DECLS
