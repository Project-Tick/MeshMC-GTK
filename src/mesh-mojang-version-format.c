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

#include "mesh-mojang-version-format.h"

#include "mesh-onesix-version-format.h"
#include "mesh-parse-utils.h"

MeshVersionFile *
mesh_mojang_version_read (JsonNode *document, GError **error)
{
  JsonObject *input = mesh_json_require_object (document, "Mojang version", error);
  if (!input)
    return NULL;
  const gchar *id = mesh_json_require_string (json_object_get_member (input, "id"), "Mojang version ID", error);
  if (!id)
    return NULL;
  g_autoptr (JsonObject) patch = json_object_new ();
  JsonObjectIter iter;
  const gchar *key;
  JsonNode *node;
  json_object_iter_init (&iter, input);
  while (json_object_iter_next (&iter, &key, &node))
    json_object_set_member (patch, key, json_node_copy (node));
  json_object_set_string_member (patch, "name", "Minecraft");
  json_object_set_string_member (patch, "uid", "net.minecraft");
  json_object_set_string_member (patch, "version", id);
  return mesh_onesix_version_read (patch, FALSE, error);
}

JsonNode *
mesh_mojang_version_write (MeshVersionFile *file)
{
  JsonNode *node = mesh_onesix_version_write (file);
  JsonObject *document = json_node_get_object (node);
  const gchar *const patch_fields[] = { "formatVersion", "name", "uid", "version", "mainJar", NULL };
  for (guint i = 0; patch_fields[i]; ++i)
    json_object_remove_member (document, patch_fields[i]);
  const gchar *const time_fields[] = { "releaseTime", "time", NULL };
  for (guint i = 0; time_fields[i]; ++i)
    {
      g_autoptr (GDateTime) time = mesh_version_file_time (file, time_fields[i]);
      if (time)
        {
          g_autofree gchar *text = mesh_minecraft_format_timestamp (time);
          json_object_set_string_member (document, time_fields[i], text);
        }
    }
  return node;
}
