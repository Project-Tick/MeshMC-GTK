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

#include "mesh-solder-pack-manifest.h"

static void
mod_free (gpointer data)
{
  MeshSolderMod *mod = data;
  g_free (mod->name);
  g_free (mod->version);
  g_free (mod->md5);
  g_free (mod->uri);
  g_free (mod);
}

void
mesh_solder_build_free (MeshSolderBuild *build)
{
  g_free (build->minecraft);
  g_ptr_array_unref (build->mods);
  g_free (build);
}

static const gchar *
field (JsonObject *object, const gchar *key, GError **error)
{
  return mesh_json_require_string (json_object_get_member (object, key), key, error);
}

MeshSolderBuild *
mesh_solder_build_parse (GBytes *bytes, GError **error)
{
  g_autoptr (JsonNode) doc = mesh_json_parse (bytes, TRUE, error);
  JsonObject *root = doc ? mesh_json_require_object (doc, "Solder build", error) : NULL;
  if (!root)
    return NULL;
  const gchar *minecraft = field (root, "minecraft", error);
  if (!minecraft)
    return NULL;
  JsonArray *entries = mesh_json_require_array (json_object_get_member (root, "mods"), "Solder mods", error);
  if (!entries)
    return NULL;
  g_autoptr (MeshSolderBuild) build = g_new0 (MeshSolderBuild, 1);
  build->minecraft = g_strdup (minecraft);
  build->mods = g_ptr_array_new_with_free_func (mod_free);
  for (guint i = 0; i < json_array_get_length (entries); ++i)
    {
      JsonObject *entry = mesh_json_require_object (json_array_get_element (entries, i), "Solder mod", error);
      if (!entry)
        return NULL;
      MeshSolderMod *mod = g_new0 (MeshSolderMod, 1);
      g_ptr_array_add (build->mods, mod);
      mod->name = g_strdup (field (entry, "name", error));
      mod->version = mod->name ? g_strdup (field (entry, "version", error)) : NULL;
      mod->md5 = mod->version ? g_strdup (field (entry, "md5", error)) : NULL;
      mod->uri = mod->md5 ? g_strdup (field (entry, "url", error)) : NULL;
      if (!mod->uri)
        return NULL;
    }
  return g_steal_pointer (&build);
}

gchar **
mesh_solder_versions_parse (GBytes *bytes, gchar **recommended, gchar **latest, GError **error)
{
  g_autoptr (JsonNode) doc = mesh_json_parse (bytes, TRUE, error);
  JsonObject *root = doc ? mesh_json_require_object (doc, "Solder pack", error) : NULL;
  if (!root)
    return NULL;
  const gchar *chosen = field (root, "recommended", error);
  const gchar *newest = chosen ? field (root, "latest", error) : NULL;
  JsonArray *array = newest ? mesh_json_require_array (json_object_get_member (root, "builds"), "Solder builds", error) : NULL;
  if (!array)
    return NULL;
  g_auto (GStrv) versions = g_new0 (gchar *, json_array_get_length (array) + 1);
  for (guint i = 0; i < json_array_get_length (array); ++i)
    {
      const gchar *version = mesh_json_require_string (json_array_get_element (array, i), "build version", error);
      if (!version)
        return NULL;
      versions[i] = g_strdup (version);
    }
  if (recommended)
    *recommended = g_strdup (chosen);
  if (latest)
    *latest = g_strdup (newest);
  return g_steal_pointer (&versions);
}
