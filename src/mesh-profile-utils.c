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

#include "mesh-profile-utils.h"

#include "mesh-onesix-version-format.h"
#include "mesh-version-filter-data.h"

GStrv
mesh_profile_read_order (const gchar *path, GError **error)
{
  g_autoptr (JsonNode) document = mesh_json_read (path, TRUE, error);
  if (!document)
    return NULL;
  JsonObject *object = mesh_json_require_object (document, "Component order", error);
  if (!object)
    return NULL;
  gint64 version;
  if (!mesh_json_require_integer (json_object_get_member (object, "version"), "version", 1, 1, &version, error))
    return NULL;
  JsonArray *order = mesh_json_require_array (json_object_get_member (object, "order"), "order", error);
  if (!order)
    return NULL;
  const guint count = json_array_get_length (order);
  g_auto (GStrv) ids = g_new0 (gchar *, (gsize) count + 1);
  for (guint i = 0; i < count; ++i)
    {
      const gchar *id = mesh_json_require_string (json_array_get_element (order, i), "Component ID", error);
      if (!id)
        return NULL;
      ids[i] = g_strdup (id);
    }
  return g_steal_pointer (&ids);
}

gboolean
mesh_profile_write_order (const gchar *path, const gchar *const *order, GError **error)
{
  g_autoptr (JsonBuilder) builder = json_builder_new ();
  json_builder_begin_object (builder);
  json_builder_set_member_name (builder, "version");
  json_builder_add_int_value (builder, 1);
  json_builder_set_member_name (builder, "order");
  json_builder_begin_array (builder);
  for (guint i = 0; order && order[i]; ++i)
    json_builder_add_string_value (builder, order[i]);
  json_builder_end_array (builder);
  json_builder_end_object (builder);
  g_autoptr (JsonNode) node = json_builder_get_root (builder);
  return mesh_json_write (node, path, error);
}

MeshVersionFile *
mesh_profile_read_patch (const gchar *path, gboolean text_only, gboolean require_order, GError **error)
{
  g_autoptr (JsonNode) document = mesh_json_read (path, text_only, error);
  if (!document)
    return NULL;
  JsonObject *object = mesh_json_require_object (document, "Profile patch", error);
  return object ? mesh_onesix_version_read (object, require_order, error) : NULL;
}

gboolean
mesh_profile_write_patch (const gchar *path, MeshVersionFile *patch, GError **error)
{
  g_autoptr (JsonNode) document = mesh_onesix_version_write (patch);
  return mesh_json_write (document, path, error);
}

MeshVersionFile *
mesh_profile_without_lwjgl (MeshVersionFile *patch, GError **error)
{
  g_autoptr (JsonArray) filtered = json_array_new ();
  const GPtrArray *libraries = mesh_version_file_libraries (patch, MESH_VERSION_LIBRARIES);
  JsonObject *original = mesh_version_file_document (patch);
  JsonNode *node = json_object_get_member (original, "libraries");
  if (!node)
    return mesh_version_file_ref (patch);
  JsonArray *source = json_node_get_array (node);
  for (guint i = 0; i < libraries->len; ++i)
    if (!mesh_minecraft_is_lwjgl_library (mesh_library_coordinate (libraries->pdata[i])))
      json_array_add_element (filtered, json_node_copy (json_array_get_element (source, i)));
  if (json_array_get_length (filtered) == libraries->len)
    return mesh_version_file_ref (patch);

  g_autoptr (JsonNode) copy = mesh_onesix_version_write (patch);
  JsonObject *object = json_node_get_object (copy);
  json_object_set_array_member (object, "libraries", g_steal_pointer (&filtered));
  return mesh_onesix_version_read (object, FALSE, error);
}
