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

#include "mesh-pack-browser-page.h"

MeshPageSpec
mesh_modrinth_page_new (GtkWindow *dialog, SoupSession *session, MeshHttpCache *cache)
{
  const gchar *const sorts[] = { "Sort by relevance", "Sort by total downloads", "Sort by follow count",
                                 "Sort by creation date", "Sort by last updated", NULL };
  return mesh_pack_browser_page_new (dialog, session, cache, MESH_CONTENT_MODRINTH, "modrinth", "Modrinth",
                                     NULL, "ModrinthPage|", sorts);
}
