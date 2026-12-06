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

#include "mesh-meta-cache-sink.h"

gboolean
mesh_net_cache_can_revalidate (MeshCacheEntry *entry)
{
  return entry && mesh_net_file_has_data (mesh_cache_entry_path (entry));
}

void
mesh_net_cache_complete (MeshHttpCache *cache, MeshCacheEntry *entry, const gchar *md5, const gchar *etag, const gchar *last_modified)
{
  if (cache && entry)
    mesh_http_cache_update (cache, entry, md5, etag, last_modified);
}
