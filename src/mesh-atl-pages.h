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

#include "mesh-atl-pack-index.h"
#include "mesh-pack-browser-page.h"

typedef struct
{
  gchar *term;
  guint sort;
} AtlCatalogueFilter;

GPtrArray *mesh_atl_list_model_parse (GBytes *bytes, GError **error);
gboolean mesh_atl_filter_matches (gpointer item, gpointer data);
gint mesh_atl_filter_compare (gconstpointer left, gconstpointer right, gpointer data);
