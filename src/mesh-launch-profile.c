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

#include "mesh-launch-profile.h"

#include "mesh-version-compare.h"

struct _MeshLaunchProfile
{
  MeshOpSys system;
  GHashTable *strings;
  GHashTable *traits;
  GPtrArray *tweakers;
  GPtrArray *warnings;
  GPtrArray *libraries[MESH_VERSION_LIBRARY_KIND_COUNT];
  GPtrArray *natives;
  MeshLibrary *main_jar;
  MeshVersionFile *asset_source;
  MeshMojangDownloadInfo *legacy_assets;
};

MeshLaunchProfile *
mesh_launch_profile_new (MeshOpSys system)
{
  MeshLaunchProfile *profile = g_new0 (MeshLaunchProfile, 1);
  profile->system = system;
  profile->strings = g_hash_table_new_full (g_str_hash, g_str_equal, NULL, g_free);
  profile->traits = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, NULL);
  profile->tweakers = g_ptr_array_new_with_free_func (g_free);
  profile->warnings = g_ptr_array_new_with_free_func (g_free);
  for (guint i = 0; i < G_N_ELEMENTS (profile->libraries); ++i)
    profile->libraries[i] = g_ptr_array_new_with_free_func ((GDestroyNotify) mesh_library_unref);
  profile->natives = g_ptr_array_new_with_free_func ((GDestroyNotify) mesh_library_unref);
  profile->legacy_assets = mesh_mojang_asset_index_legacy ("legacy");
  return profile;
}

void
mesh_launch_profile_clear (MeshLaunchProfile *profile)
{
  g_hash_table_remove_all (profile->strings);
  g_hash_table_remove_all (profile->traits);
  g_ptr_array_set_size (profile->tweakers, 0);
  g_ptr_array_set_size (profile->warnings, 0);
  for (guint i = 0; i < G_N_ELEMENTS (profile->libraries); ++i)
    g_ptr_array_set_size (profile->libraries[i], 0);
  g_ptr_array_set_size (profile->natives, 0);
  g_clear_pointer (&profile->main_jar, mesh_library_unref);
  g_clear_pointer (&profile->asset_source, mesh_version_file_unref);
}

void
mesh_launch_profile_free (MeshLaunchProfile *profile)
{
  mesh_launch_profile_clear (profile);
  g_hash_table_unref (profile->strings);
  g_hash_table_unref (profile->traits);
  g_ptr_array_unref (profile->tweakers);
  g_ptr_array_unref (profile->warnings);
  for (guint i = 0; i < G_N_ELEMENTS (profile->libraries); ++i)
    g_ptr_array_unref (profile->libraries[i]);
  g_ptr_array_unref (profile->natives);
  mesh_mojang_download_free (profile->legacy_assets);
  g_free (profile);
}

static void
apply_string (MeshLaunchProfile *profile, MeshVersionFile *patch, const gchar *key)
{
  const gchar *value = mesh_version_file_string (patch, key);
  if (*value)
    g_hash_table_replace (profile->strings, (gpointer) key, g_strdup (value));
}

static void
apply_library (GPtrArray *list, MeshLibrary *library)
{
  const MeshGradleSpecifier *coordinate = mesh_library_coordinate (library);
  for (guint i = 0; i < list->len; ++i)
    {
      MeshLibrary *existing = list->pdata[i];
      const MeshGradleSpecifier *current = mesh_library_coordinate (existing);
      if (mesh_gradle_specifier_match_name (coordinate, current))
        {
          if (mesh_version_compare (mesh_gradle_specifier_version (coordinate), mesh_gradle_specifier_version (current)) > 0)
            {
              list->pdata[i] = mesh_library_ref (library);
              mesh_library_unref (existing);
            }
          return;
        }
    }
  g_ptr_array_add (list, mesh_library_ref (library));
}

static void
apply_libraries (MeshLaunchProfile *profile, MeshVersionFile *patch, MeshVersionLibraryKind kind)
{
  const GPtrArray *input = mesh_version_file_libraries (patch, kind);
  for (guint i = 0; i < input->len; ++i)
    {
      MeshLibrary *library = input->pdata[i];
      if (kind == MESH_VERSION_JAR_MODS)
        g_ptr_array_add (profile->libraries[kind], mesh_library_ref (library));
      else if (kind == MESH_VERSION_MODS)
        apply_library (profile->libraries[kind], library);
      else if (mesh_library_is_active (library, profile->system))
        {
          const gboolean native = mesh_library_is_native (library);
          if (kind == MESH_VERSION_LIBRARIES)
            apply_library (native ? profile->natives : profile->libraries[kind], library);
          else if (!native)
            g_ptr_array_add (profile->libraries[kind], mesh_library_ref (library));
        }
    }
}

void
mesh_launch_profile_apply (MeshLaunchProfile *profile, MeshVersionFile *patch)
{
  if (g_str_equal (mesh_version_file_string (patch, "uid"), "net.minecraft"))
    {
      apply_string (profile, patch, "version");
      apply_string (profile, patch, "type");
      if (mesh_version_file_asset_index (patch))
        {
          MeshVersionFile *source = mesh_version_file_ref (patch);
          g_clear_pointer (&profile->asset_source, mesh_version_file_unref);
          profile->asset_source = source;
        }
    }

  apply_string (profile, patch, "mainClass");
  apply_string (profile, patch, "appletClass");
  apply_string (profile, patch, "minecraftArguments");
  MeshLibrary *main_jar = mesh_version_file_main_jar (patch);
  if (main_jar)
    {
      mesh_library_ref (main_jar);
      g_clear_pointer (&profile->main_jar, mesh_library_unref);
      profile->main_jar = main_jar;
    }
  JsonObject *document = mesh_version_file_document (patch);
  JsonNode *traits_node = json_object_get_member (document, "+traits");
  JsonArray *traits = traits_node ? json_node_get_array (traits_node) : NULL;
  for (guint i = 0; traits && i < json_array_get_length (traits); ++i)
    g_hash_table_add (profile->traits, g_strdup (json_array_get_string_element (traits, i)));
  JsonNode *tweakers_node = json_object_get_member (document, "+tweakers");
  JsonArray *tweakers = tweakers_node ? json_node_get_array (tweakers_node) : NULL;
  for (guint i = 0; i < profile->tweakers->len;)
    {
      gboolean replaced = FALSE;
      for (guint j = 0; tweakers && j < json_array_get_length (tweakers); ++j)
        if (g_str_equal (profile->tweakers->pdata[i], json_array_get_string_element (tweakers, j)))
          {
            replaced = TRUE;
            break;
          }
      if (replaced)
        g_ptr_array_remove_index (profile->tweakers, i);
      else
        ++i;
    }
  for (guint i = 0; tweakers && i < json_array_get_length (tweakers); ++i)
    g_ptr_array_add (profile->tweakers, g_strdup (json_array_get_string_element (tweakers, i)));

  for (guint i = 0; i < G_N_ELEMENTS (profile->libraries); ++i)
    apply_libraries (profile, patch, i);
  const GPtrArray *warnings = mesh_version_file_warnings (patch);
  for (guint i = 0; i < warnings->len; ++i)
    g_ptr_array_add (profile->warnings, g_strdup (warnings->pdata[i]));
}

const gchar *
mesh_launch_profile_string (const MeshLaunchProfile *profile, const gchar *key)
{
  const gchar *value = g_hash_table_lookup (profile->strings, key);
  return value ? value : "";
}

static gint
compare_traits (gconstpointer a, gconstpointer b, gpointer data)
{
  (void) data;
  return g_strcmp0 (*(const gchar *const *) a, *(const gchar *const *) b);
}

GStrv
mesh_launch_profile_traits (const MeshLaunchProfile *profile)
{
  guint length;
  g_autofree const gchar **keys = (const gchar **) g_hash_table_get_keys_as_array (profile->traits, &length);
  g_sort_array (keys, length, sizeof *keys, compare_traits, NULL);
  return g_strdupv ((GStrv) keys);
}

gboolean
mesh_launch_profile_has_trait (const MeshLaunchProfile *profile, const gchar *trait)
{
  return g_hash_table_contains (profile->traits, trait);
}

const GPtrArray *
mesh_launch_profile_tweakers (const MeshLaunchProfile *profile)
{
  return profile->tweakers;
}

const GPtrArray *
mesh_launch_profile_warnings (const MeshLaunchProfile *profile)
{
  return profile->warnings;
}

const MeshMojangDownloadInfo *
mesh_launch_profile_assets (const MeshLaunchProfile *profile)
{
  return profile->asset_source ? mesh_version_file_asset_index (profile->asset_source) : profile->legacy_assets;
}

const GPtrArray *
mesh_launch_profile_libraries (const MeshLaunchProfile *profile, MeshVersionLibraryKind kind)
{
  g_return_val_if_fail ((guint) kind < G_N_ELEMENTS (profile->libraries), NULL);
  return profile->libraries[kind];
}

const GPtrArray *
mesh_launch_profile_natives (const MeshLaunchProfile *profile)
{
  return profile->natives;
}

MeshLibrary *
mesh_launch_profile_main_jar (const MeshLaunchProfile *profile)
{
  return profile->main_jar;
}

static void
append_paths (GPtrArray *output, const MeshLibrary *library, MeshOpSys system, guint java_bits, const gchar *library_directory, const gchar *override_directory)
{
  g_autoptr (GPtrArray) files = mesh_library_files (library, system, library_directory, override_directory);
  for (guint i = 0; i < files->len; ++i)
    {
      const MeshLibraryFile *file = files->pdata[i];
      if (file->architecture_bits == 0 || file->architecture_bits == java_bits)
        g_ptr_array_add (output, g_strdup (file->path));
    }
}

void
mesh_launch_profile_collect_classpath (const MeshLaunchProfile *profile, guint java_bits, const gchar *library_directory, const gchar *override_directory, const gchar *temp_directory, GPtrArray *jars, GPtrArray *natives)
{
  g_ptr_array_set_size (jars, 0);
  g_ptr_array_set_size (natives, 0);
  const GPtrArray *libraries = profile->libraries[MESH_VERSION_LIBRARIES];
  for (guint i = 0; i < libraries->len; ++i)
    append_paths (jars, libraries->pdata[i], profile->system, java_bits, library_directory, override_directory);
  if (profile->main_jar)
    {
      if (profile->libraries[MESH_VERSION_JAR_MODS]->len)
        {
          g_autofree gchar *temp = g_canonicalize_filename (temp_directory ? temp_directory : ".", NULL);
          g_ptr_array_add (jars, g_build_filename (temp, "minecraft.jar", NULL));
        }
      else
        append_paths (jars, profile->main_jar, profile->system, java_bits, library_directory, override_directory);
    }
  for (guint i = 0; i < profile->natives->len; ++i)
    append_paths (natives, profile->natives->pdata[i], profile->system, java_bits, library_directory, override_directory);
}
