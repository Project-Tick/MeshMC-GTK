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
#include "mesh-skin-types.h"

#define MESH_SKIN_MAX_BYTES (64 * 64 * 4)
#define MESH_CAPE_MAX_BYTES (256 * 128 * 4)

GdkPixbuf *mesh_skin_decode (GBytes *bytes, GError **error);
GdkPixbuf *mesh_cape_decode (GBytes *bytes, GError **error);
gchar *mesh_skin_hash (GdkPixbuf *pixels);
GBytes *mesh_skin_resource (const gchar *group, const gchar *file, GError **error);
GdkPixbuf *mesh_skin_placeholder (const gchar *filename);
