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

typedef struct _SoupSession SoupSession;

#define MESH_TYPE_CAPE_CACHE (mesh_cape_cache_get_type ())
G_DECLARE_FINAL_TYPE (MeshCapeCache, mesh_cape_cache, MESH, CAPE_CACHE, GObject)

/* Reads and writes the existing capes.dat wire format. Signal: cape-ready (id). */
MeshCapeCache *mesh_cape_cache_new (const gchar *path, SoupSession *session);
GdkPixbuf *mesh_cape_cache_get (MeshCapeCache *cache, const gchar *id);
gboolean mesh_cape_cache_put (MeshCapeCache *cache, const gchar *id, GBytes *png, GError **error);
gboolean mesh_cape_cache_save (MeshCapeCache *cache, GError **error);
void mesh_cape_cache_request (MeshCapeCache *cache, const gchar *id, const gchar *url);
