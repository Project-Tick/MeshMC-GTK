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

#include "mesh-ftb-legacy-pages.h"
#include "mesh-version-compare.h"

void
mesh_ftb_list_model_add (GListStore *rows, GPtrArray *packs)
{
  while (packs->len)
    {
      MeshFtbPack *pack = g_ptr_array_steal_index_fast (packs, packs->len - 1);
      const MeshContentProjectInfo info = { .id = pack->directory, .name = pack->name, .description = pack->description, .authors = pack->author };
      g_autoptr (MeshContentProject) row = mesh_content_project_new (&info);
      g_object_set_data_full (G_OBJECT (row), "mesh-ftb-pack", pack, (GDestroyNotify) mesh_ftb_pack_free);
      g_list_store_append (rows, row);
    }
}

gint
mesh_ftb_list_model_compare (gconstpointer left, gconstpointer right, gpointer sort)
{
  const MeshFtbPack *a = g_object_get_data (G_OBJECT ((gpointer) left), "mesh-ftb-pack");
  const MeshFtbPack *b = g_object_get_data (G_OBJECT ((gpointer) right), "mesh-ftb-pack");
  if (*(guint *) sort == 0)
    {
      gint order = mesh_version_compare (b->minecraft, a->minecraft);
      if (order)
        return order;
    }
  g_autofree gchar *a_key = g_utf8_collate_key_for_filename (a->name, -1);
  g_autofree gchar *b_key = g_utf8_collate_key_for_filename (b->name, -1);
  return strcmp (a_key, b_key);
}
