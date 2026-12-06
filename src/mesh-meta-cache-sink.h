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

#include "mesh-file-sink.h"
#include "mesh-http-meta-cache.h"

G_BEGIN_DECLS

gboolean mesh_net_cache_can_revalidate (MeshCacheEntry *entry);
void mesh_net_cache_complete (MeshHttpCache *cache, MeshCacheEntry *entry, const gchar *md5, const gchar *etag, const gchar *last_modified);

G_END_DECLS
