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

#include "mesh-pack-browser-page.h"

typedef struct
{
  gchar *url, *minecraft, *current, *endpoint;
  gchar *website, *description, *author;
  GStrv versions;
} MeshTechnicPack;

gchar *mesh_technic_search_uri (const gchar *term, gboolean *single);
gchar *mesh_technic_pack_uri (const gchar *slug);
GPtrArray *mesh_technic_model_parse_results (GBytes *bytes, gboolean single, GError **error);
gboolean mesh_technic_model_parse_detail (GBytes *bytes, const gchar *slug, MeshTechnicPack *pack, GError **error);
void mesh_technic_pack_clear (MeshTechnicPack *pack);
