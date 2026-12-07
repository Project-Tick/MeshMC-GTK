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

#include "mesh-managed-pack-versions.h"
#include "mesh-i18n.h"
#include "mesh-modrinth-content-model.h"

static void
version_free (gpointer data)
{
  MeshManagedPackVersion *version = data;
  g_free (version->id);
  g_free (version->name);
  g_free (version->version);
  g_strfreev (version->minecraft);
  g_free (version->uri);
  g_free (version->filename);
  g_free (version->changelog);
  g_free (version);
}

static gint
compare_cf (gconstpointer a, gconstpointer b)
{
  const MeshManagedPackVersion *first = *(MeshManagedPackVersion *const *) a;
  const MeshManagedPackVersion *second = *(MeshManagedPackVersion *const *) b;
  const gint64 left = g_ascii_strtoll (first->id, NULL, 10);
  const gint64 right = g_ascii_strtoll (second->id, NULL, 10);
  return (right > left) - (left > right);
}

static gchar **
game_versions (JsonObject *object, const gchar *key, gboolean flame)
{
  JsonArray *array = mesh_json_require_array (json_object_get_member (object, key), key, NULL);
  if (!array && flame)
    array = mesh_json_require_array (json_object_get_member (object, "gameVersion"), key, NULL);
  g_autoptr (GPtrArray) versions = g_ptr_array_new_with_free_func (g_free);
  for (guint i = 0; array && i < json_array_get_length (array); ++i)
    {
      const gchar *value = mesh_json_require_string (json_array_get_element (array, i), key, NULL);
      if (value && *value && (!flame || (g_ascii_isdigit (*value) && strchr (value, '.'))))
        g_ptr_array_add (versions, g_strdup (value));
    }
  g_ptr_array_add (versions, NULL);
  return (gchar **) g_ptr_array_steal (versions, NULL);
}

GPtrArray *
mesh_managed_pack_versions_parse (MeshContentProvider provider, GBytes *bytes, GError **error)
{
  g_autoptr (JsonNode) root = mesh_json_parse (bytes, TRUE, error);
  if (!root)
    return NULL;
  const gboolean flame = provider == MESH_CONTENT_CURSEFORGE;
  JsonNode *entries = root;
  if (flame && JSON_NODE_HOLDS_OBJECT (root))
    entries = json_object_get_member (json_node_get_object (root), "data");
  JsonArray *array = mesh_json_require_array (entries, "pack versions", error);
  if (!array)
    return NULL;
  GPtrArray *result = g_ptr_array_new_with_free_func (version_free);
  for (guint i = 0; i < json_array_get_length (array); ++i)
    {
      JsonObject *row = mesh_json_require_object (json_array_get_element (array, i), "pack version", NULL);
      if (!row)
        continue;
      const gint64 number = flame ? json_object_get_int_member_with_default (row, "id", 0) : 0;
      const gchar *id = flame ? NULL : json_object_get_string_member_with_default (row, "id", NULL);
      if (flame ? number <= 0 : !id || !*id)
        continue;
      MeshManagedPackVersion *version = g_new0 (MeshManagedPackVersion, 1);
      version->id = flame ? g_strdup_printf ("%" G_GINT64_FORMAT, number) : g_strdup (id);
      version->name = g_strdup (json_object_get_string_member_with_default (row, flame ? "displayName" : "name", NULL));
      version->version = flame ? NULL : g_strdup (json_object_get_string_member_with_default (row, "version_number", NULL));
      version->minecraft = game_versions (row, flame ? "gameVersions" : "game_versions", flame);
      if (flame)
        {
          gint64 release = json_object_get_int_member_with_default (row, "releaseType", 0);
          version->release = release >= 1 && release <= 3 ? release : MESH_PACK_UNKNOWN;
          version->uri = g_strdup (json_object_get_string_member_with_default (row, "downloadUrl", NULL));
          version->filename = g_strdup (json_object_get_string_member_with_default (row, "fileName", NULL));
        }
      else
        {
          const gchar *release = json_object_get_string_member_with_default (row, "version_type", "");
          version->release = g_str_equal (release, "release") ? MESH_PACK_RELEASE : g_str_equal (release, "beta") ? MESH_PACK_BETA
                                                                                : g_str_equal (release, "alpha")  ? MESH_PACK_ALPHA
                                                                                                                  : MESH_PACK_UNKNOWN;
          version->changelog = g_strdup (json_object_get_string_member_with_default (row, "changelog", ""));
          version->changelog_loaded = TRUE;
          JsonObject *file = mesh_modrinth_primary_file (row);
          if (file)
            {
              version->uri = g_strdup (json_object_get_string_member_with_default (file, "url", NULL));
              version->filename = g_strdup (json_object_get_string_member_with_default (file, "filename", NULL));
            }
        }
      if (!version->name || !*version->name)
        g_set_str (&version->name, version->version ? version->version : version->filename ? version->filename
                                                                                           : version->id);
      g_ptr_array_add (result, version);
    }
  if (flame)
    g_ptr_array_sort (result, compare_cf);
  return result;
}

gchar *
mesh_managed_pack_changelog_parse (GBytes *bytes, GError **error)
{
  g_autoptr (JsonNode) root = mesh_json_parse (bytes, TRUE, error);
  JsonObject *object = root ? mesh_json_require_object (root, "pack changelog", error) : NULL;
  return object ? g_strdup (json_object_get_string_member_with_default (object, "data", "")) : NULL;
}

gchar *
mesh_managed_pack_version_label (const MeshManagedPackVersion *version)
{
  const gchar *name = version->name && *version->name ? version->name : version->id;
  GString *label = g_string_new (name);
  gboolean has_game = FALSE;
  for (guint i = 0; version->minecraft && version->minecraft[i]; ++i)
    has_game |= strstr (name, version->minecraft[i]) != NULL;
  if (!has_game && version->minecraft && *version->minecraft)
    {
      g_autofree gchar *game = mesh_format (_ (" for %1"), (const gchar *const[]){ version->minecraft[0], NULL });
      g_string_append (label, game);
    }
  if (version->version && *version->version && !strstr (name, version->version))
    g_string_append_printf (label, " — %s", version->version);
  static const gchar *const releases[] = { "", "Release", "Beta", "Alpha" };
  if (version->release > MESH_PACK_UNKNOWN && version->release <= MESH_PACK_ALPHA)
    g_string_append_printf (label, " [%s]", releases[version->release]);
  return g_string_free_and_steal (label);
}

gint
mesh_managed_pack_version_find (const GPtrArray *versions, const gchar *value, gboolean by_name)
{
  g_autofree gchar *target = g_strdup (value ? value : "");
  g_strstrip (target);
  if (!*target)
    return -1;
  for (guint i = 0; i < versions->len; ++i)
    {
      const MeshManagedPackVersion *entry = versions->pdata[i];
      g_autofree gchar *match = g_strdup (by_name ? entry->name : entry->id);
      if (match && g_str_equal (g_strstrip (match), target))
        return i;
    }
  return -1;
}
