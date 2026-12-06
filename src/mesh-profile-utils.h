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

#include "mesh-version-file.h"

G_BEGIN_DECLS

GStrv mesh_profile_read_order (const gchar *path, GError **error);
gboolean mesh_profile_write_order (const gchar *path, const gchar *const *order, GError **error);

/* With text_only disabled this also reads legacy binary JSON patches. */
MeshVersionFile *mesh_profile_read_patch (const gchar *path, gboolean text_only, gboolean require_order, GError **error);
gboolean mesh_profile_write_patch (const gchar *path, MeshVersionFile *patch, GError **error);

/* Returns an owned patch. */
MeshVersionFile *mesh_profile_without_lwjgl (MeshVersionFile *patch, GError **error);

G_END_DECLS
