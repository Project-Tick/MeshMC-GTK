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

#include "mesh-atl-pack-manifest.h"

JsonObject *
mesh_atl_manifest_parse (GBytes *bytes, GError **error)
{
  g_autoptr (JsonNode) root = mesh_json_parse (bytes, TRUE, error);
  JsonObject *object = root ? mesh_json_require_object (root, "ATLauncher manifest", error) : NULL;
  if (!object || !mesh_json_require_string (json_object_get_member (object, "version"), "pack version", error) ||
      !mesh_json_require_string (json_object_get_member (object, "minecraft"), "Minecraft version", error))
    return NULL;
  const gchar *const lists[] = { "mods", "libraries", NULL };
  for (guint i = 0; lists[i]; ++i)
    {
      JsonNode *node = json_object_get_member (object, lists[i]);
      if (!node)
        continue;
      JsonArray *entries = mesh_json_require_array (node, lists[i], error);
      if (!entries)
        return NULL;
      for (guint j = 0; j < json_array_get_length (entries); ++j)
        {
          JsonObject *entry = mesh_json_require_object (json_array_get_element (entries, j), "ATLauncher file", error);
          if (!entry || !mesh_json_require_string (json_object_get_member (entry, "file"), "file", error) ||
              !mesh_json_require_string (json_object_get_member (entry, "url"), "URL", error) ||
              !mesh_json_require_string (json_object_get_member (entry, "download"), "download type", error))
            return NULL;
        }
    }
  return json_object_ref (object);
}

const gchar *
mesh_atl_mod_directory (const gchar *type, const gchar *minecraft, gchar **owned)
{
  static const gchar *const types[] = { "root", "forge", "jar", "mods", "flan", "ic2lib", "denlib", "coremods", "plugins", "texturepack", "resourcepack", "shaderpack", "texturepackextract", "resourcepackextract" };
  static const gchar *const dirs[] = { "", "jarmods", "jarmods", "mods", "Flan", "mods/ic2", "mods/denlib", "coremods", "plugins", "texturepacks", "resourcepacks", "shaderpacks", "texturepacks/extracted", "resourcepacks/extracted" };
  if (!type)
    return NULL;
  if (g_str_equal (type, "dependency") || g_str_equal (type, "depandency"))
    return *owned = g_strconcat ("mods/", minecraft, NULL);
  for (guint i = 0; i < G_N_ELEMENTS (types); ++i)
    if (g_ascii_strcasecmp (type, types[i]) == 0)
      return dirs[i];
  return NULL;
}
