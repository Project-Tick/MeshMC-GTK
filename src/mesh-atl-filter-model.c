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

#include "mesh-atl-pages.h"
#include "mesh-version-compare.h"

gboolean
mesh_atl_filter_matches (gpointer item, gpointer data)
{
  AtlCatalogueFilter *filter = data;
  if (!filter->term || !*filter->term)
    return TRUE;
  const MeshContentProjectInfo *info = mesh_content_project_info (item);
  g_autofree gchar *name = g_utf8_casefold (info->name, -1);
  return strstr (name, filter->term) != NULL;
}

gint
mesh_atl_filter_compare (gconstpointer left, gconstpointer right, gpointer data)
{
  AtlCatalogueFilter *filter = data;
  const MeshAtlPack *a = g_object_get_data (G_OBJECT ((gpointer) left), "mesh-atl-pack");
  const MeshAtlPack *b = g_object_get_data (G_OBJECT ((gpointer) right), "mesh-atl-pack");
  if (filter->sort == 0 && a->position != b->position)
    return a->position > b->position ? -1 : 1;
  if (filter->sort == 2)
    {
      const MeshAtlVersion *one = a->versions->pdata[0], *two = b->versions->pdata[0];
      gint order = mesh_version_compare (two->minecraft, one->minecraft);
      if (order)
        return order;
    }
  g_autofree gchar *a_key = g_utf8_collate_key_for_filename (a->name, -1);
  g_autofree gchar *b_key = g_utf8_collate_key_for_filename (b->name, -1);
  return strcmp (a_key, b_key);
}
