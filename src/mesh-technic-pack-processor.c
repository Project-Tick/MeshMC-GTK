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

#include "mesh-technic-pack-processor.h"

#include "mesh-ini-file.h"
#include "mesh-pack-profile.h"
#include "mesh-zip.h"

#define MAX_VERSION_SIZE (4 * 1024 * 1024)

static gboolean
add_libraries (GHashTable *components, JsonObject *root, const gchar *minecraft)
{
  static const gchar *const groups[] = { "net.minecraftforge", "net.neoforged", "net.fabricmc", "org.quiltmc" };
  static const gchar *const uids[] = { "net.minecraftforge", "net.neoforged", "net.fabricmc.fabric-loader", "org.quiltmc.quilt-loader" };
  JsonArray *list = mesh_json_require_array (json_object_get_member (root, "libraries"), "libraries", NULL);
  for (guint i = 0; list && i < json_array_get_length (list); ++i)
    {
      JsonObject *library = mesh_json_require_object (json_array_get_element (list, i), "library", NULL);
      const gchar *name = library ? json_object_get_string_member_with_default (library, "name", NULL) : NULL;
      g_auto (GStrv) fields = name ? g_strsplit (name, ":", 4) : NULL;
      if (!fields || g_strv_length (fields) < 3)
        continue;
      for (guint j = 0; j < G_N_ELEMENTS (groups); ++j)
        if (g_str_equal (groups[j], fields[0]))
          {
            const gchar *value = fields[2];
            g_autofree gchar *prefix = g_strconcat (minecraft, "-", NULL);
            if (j == 0 && g_str_has_prefix (value, prefix))
              value += strlen (prefix);
            g_autofree gchar *short_value = j == 0 ? g_strndup (value, strcspn (value, "-")) : g_strdup (value);
            g_hash_table_replace (components, (gpointer) uids[j], g_steal_pointer (&short_value));
            break;
          }
    }
  return TRUE;
}

static gchar *
forge_legacy (const gchar *jar, GError **error)
{
  g_autoptr (GError) problem = NULL;
  g_autoptr (GBytes) bytes = mesh_zip_read_file (jar, "forgeversion.properties", MAX_VERSION_SIZE, NULL, &problem);
  if (!bytes)
    {
      if (!g_error_matches (problem, G_IO_ERROR, G_IO_ERROR_NOT_FOUND))
        g_propagate_error (error, g_steal_pointer (&problem));
      return NULL;
    }
  g_autoptr (GHashTable) ini = mesh_ini_parse (bytes, error);
  if (!ini)
    return NULL;
  const gchar *keys[] = { "forge.major.number", "forge.minor.number", "forge.revision.number", "forge.build.number" };
  const gchar *values[5] = { NULL };
  for (guint i = 0; i < G_N_ELEMENTS (keys); ++i)
    {
      values[i] = g_hash_table_lookup (ini, keys[i]);
      if (!values[i] || !*values[i])
        {
          g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "Incomplete Forge version properties");
          return NULL;
        }
    }
  return g_strjoinv (".", (gchar **) values);
}

gboolean
mesh_technic_configure_pack (MeshInstanceTask *task, const gchar *minecraft, gboolean allow_version_only, GError **error)
{
  const gchar *stage = mesh_instance_task_options (task)->staging_path;
  g_autofree gchar *jar = g_build_filename (stage, ".minecraft", "bin", "modpack.jar", NULL);
  g_autofree gchar *json = g_build_filename (stage, ".minecraft", "bin", "version.json", NULL);
  const gboolean has_jar = g_file_test (jar, G_FILE_TEST_IS_REGULAR);
  g_autoptr (GError) missing = NULL;
  g_autoptr (GBytes) bytes = has_jar ? mesh_zip_read_file (jar, "version.json", MAX_VERSION_SIZE, NULL, &missing) : NULL;
  if (missing && !g_error_matches (missing, G_IO_ERROR, G_IO_ERROR_NOT_FOUND))
    {
      g_propagate_error (error, g_steal_pointer (&missing));
      return FALSE;
    }
  g_autoptr (JsonNode) doc = bytes ? mesh_json_parse (bytes, TRUE, error) : NULL;
  if (!bytes && !has_jar && g_file_test (json, G_FILE_TEST_IS_REGULAR))
    {
      doc = mesh_json_read (json, TRUE, error);
      if (!doc)
        return FALSE;
    }
  if (bytes && !doc)
    return FALSE;
  g_autoptr (GHashTable) components = g_hash_table_new_full (g_str_hash, g_str_equal, NULL, g_free);
  if (doc)
    {
      JsonObject *version = mesh_json_require_object (doc, "Technic version", error);
      if (!version)
        return FALSE;
      const gchar *base = json_object_get_string_member_with_default (version, "inheritsFrom", NULL);
      g_autoptr (GHashTable) fml = NULL;
      if ((!base || !*base) && has_jar)
        {
          g_autoptr (GBytes) fml_bytes = mesh_zip_read_file (jar, "fmlversion.properties", MAX_VERSION_SIZE, NULL, NULL);
          if (fml_bytes)
            fml = mesh_ini_parse (fml_bytes, NULL);
          if (fml)
            base = g_hash_table_lookup (fml, "fmlbuild.mcversion");
        }
      if (base && *base)
        minecraft = base;
      if (minecraft && *minecraft)
        {
          g_hash_table_insert (components, "net.minecraft", g_strdup (minecraft));
          add_libraries (components, version, minecraft);
        }
    }
  else if (minecraft && *minecraft && (has_jar || allow_version_only))
    g_hash_table_insert (components, "net.minecraft", g_strdup (minecraft));
  if (has_jar && !doc)
    {
      g_autoptr (GError) forge_error = NULL;
      gchar *forge = forge_legacy (jar, &forge_error);
      if (forge_error)
        {
          g_propagate_error (error, g_steal_pointer (&forge_error));
          return FALSE;
        }
      if (forge)
        g_hash_table_insert (components, "net.minecraftforge", forge);
    }
  if (!mesh_pack_write_profile (task, components, error))
    return FALSE;
  if (has_jar && !doc)
    {
      g_autoptr (MeshPackProfile) profile = mesh_pack_profile_new (stage, NULL, NULL);
      g_autofree gchar *mods = g_build_filename (stage, "jarmods", NULL);
      if (!mesh_pack_profile_reload (profile, error) || !mesh_pack_profile_install_jar (profile, jar, mods, FALSE, error))
        return FALSE;
    }
  return TRUE;
}
