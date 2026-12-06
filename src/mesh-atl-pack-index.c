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

#include "mesh-atl-pack-index.h"

static void
version_free (gpointer data)
{
  MeshAtlVersion *version = data;
  g_free (version->name);
  g_free (version->minecraft);
  g_free (version);
}

void
mesh_atl_pack_free (MeshAtlPack *pack)
{
  g_free (pack->name);
  g_free (pack->safe_name);
  g_free (pack->description);
  g_ptr_array_unref (pack->versions);
  g_free (pack);
}

MeshAtlPack *
mesh_atl_index_parse_pack (JsonObject *object, GError **error)
{
  g_autoptr (MeshAtlPack) pack = g_new0 (MeshAtlPack, 1);
  pack->versions = g_ptr_array_new_with_free_func (version_free);
  if (!mesh_json_require_integer (json_object_get_member (object, "id"), "pack id", 1, G_MAXINT64, &pack->id, error))
    return NULL;
  const gchar *name = mesh_json_require_string (json_object_get_member (object, "name"), "pack name", error);
  if (!name)
    return NULL;
  pack->name = g_strdup (name);
  g_autoptr (GString) safe = g_string_new (NULL);
  for (const gchar *p = name; *p; ++p)
    if (g_ascii_isalnum (*p))
      g_string_append_c (safe, *p);
  pack->safe_name = g_string_free_and_steal (g_steal_pointer (&safe));
  pack->description = g_strdup (json_object_get_string_member_with_default (object, "description", ""));
  pack->position = json_object_get_int_member_with_default (object, "position", 0);
  pack->private_pack = g_strcmp0 (json_object_get_string_member_with_default (object, "type", NULL), "private") == 0;
  pack->system = json_object_get_boolean_member_with_default (object, "system", FALSE);
  JsonArray *versions = mesh_json_require_array (json_object_get_member (object, "versions"), "pack versions", error);
  if (!versions)
    return NULL;
  for (guint i = 0; i < json_array_get_length (versions); ++i)
    {
      JsonObject *row = mesh_json_require_object (json_array_get_element (versions, i), "pack version", error);
      if (!row)
        return NULL;
      const gchar *label = mesh_json_require_string (json_object_get_member (row, "version"), "pack version name", error);
      const gchar *game = label ? mesh_json_require_string (json_object_get_member (row, "minecraft"), "Minecraft version", error) : NULL;
      if (!game)
        return NULL;
      MeshAtlVersion *version = g_new (MeshAtlVersion, 1);
      *version = (MeshAtlVersion){ g_strdup (label), g_strdup (game) };
      g_ptr_array_add (pack->versions, version);
    }
  return g_steal_pointer (&pack);
}
