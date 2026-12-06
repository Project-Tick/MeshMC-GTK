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

#include "mesh-version-file.h"

struct _MeshVersionFile
{
  grefcount refs;
  JsonObject *document;
  GPtrArray *requires;
  GPtrArray *conflicts;
  GPtrArray *warnings;
  GPtrArray *libraries[MESH_VERSION_LIBRARY_KIND_COUNT];
  MeshLibrary *main_jar;
  MeshMojangDownloadInfo *asset_index;
  GHashTable *downloads;
};

static gboolean
read_downloads (MeshVersionFile *file, JsonNode *node, GError **error)
{
  if (!node)
    return TRUE;
  JsonObject *downloads = mesh_json_require_object (node, "downloads", error);
  if (!downloads)
    return FALSE;
  JsonObjectIter iter;
  const gchar *key;
  json_object_iter_init (&iter, downloads);
  while (json_object_iter_next (&iter, &key, &node))
    {
      JsonObject *item = mesh_json_require_object (node, key, error);
      MeshMojangDownloadInfo *info = item ? mesh_mojang_download_read (item, error) : NULL;
      if (!info)
        return FALSE;
      g_hash_table_insert (file->downloads, g_strdup (key), info);
    }
  return TRUE;
}

MeshVersionFile *
mesh_version_file_new (JsonObject *document, GPtrArray *requires, GPtrArray *conflicts, GPtrArray *warnings, GError **error)
{
  g_autoptr (MeshVersionFile) file = g_new0 (MeshVersionFile, 1);
  g_ref_count_init (&file->refs);
  file->document = json_object_ref (document);
  file->requires = g_ptr_array_ref (requires);
  file->conflicts = g_ptr_array_ref (conflicts);
  file->warnings = g_ptr_array_ref (warnings);
  file->downloads = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, (GDestroyNotify) mesh_mojang_download_free);
  if (!read_downloads (file, json_object_get_member (document, "downloads"), error))
    return NULL;

  static const gchar *const keys[] = { "libraries", "mavenFiles", "jarMods", "mods" };
  for (guint i = 0; i < G_N_ELEMENTS (keys); ++i)
    {
      file->libraries[i] = g_ptr_array_new_with_free_func ((GDestroyNotify) mesh_library_unref);
      JsonNode *node = json_object_get_member (document, keys[i]);
      JsonArray *array = node ? json_node_get_array (node) : NULL;
      for (guint j = 0; array && j < json_array_get_length (array); ++j)
        {
          MeshLibrary *library = mesh_library_read (json_array_get_object_element (array, j), warnings, error);
          if (!library)
            return NULL;
          g_ptr_array_add (file->libraries[i], library);
        }
    }

  JsonNode *main_node = json_object_get_member (document, "mainJar");
  if (main_node)
    {
      JsonObject *main_jar = mesh_json_require_object (main_node, "mainJar", error);
      file->main_jar = main_jar ? mesh_library_read (main_jar, warnings, error) : NULL;
      if (!file->main_jar)
        return NULL;
    }
  JsonNode *asset_node = json_object_get_member (document, "assetIndex");
  if (asset_node)
    {
      JsonObject *asset = mesh_json_require_object (asset_node, "assetIndex", error);
      file->asset_index = asset ? mesh_mojang_asset_index_read (asset, error) : NULL;
      if (!file->asset_index)
        return NULL;
    }
  else
    {
      const gchar *asset_id = mesh_version_file_string (file, "assets");
      if (*asset_id && !mesh_meta_valid_segment (asset_id))
        {
          g_set_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "Invalid asset index ID: %s", asset_id);
          return NULL;
        }
      if (*asset_id)
        file->asset_index = mesh_mojang_asset_index_legacy (asset_id);
    }
  return g_steal_pointer (&file);
}

MeshVersionFile *
mesh_version_file_ref (MeshVersionFile *file)
{
  g_ref_count_inc (&file->refs);
  return file;
}
void
mesh_version_file_unref (MeshVersionFile *file)
{
  if (g_ref_count_dec (&file->refs))
    {
      json_object_unref (file->document);
      g_ptr_array_unref (file->requires);
      g_ptr_array_unref (file->conflicts);
      g_ptr_array_unref (file->warnings);
      for (guint i = 0; i < G_N_ELEMENTS (file->libraries); ++i)
        g_clear_pointer (&file->libraries[i], g_ptr_array_unref);
      g_clear_pointer (&file->main_jar, mesh_library_unref);
      g_clear_pointer (&file->asset_index, mesh_mojang_download_free);
      g_hash_table_unref (file->downloads);
      g_free (file);
    }
}
JsonObject *
mesh_version_file_document (MeshVersionFile *file)
{
  return file->document;
}
GPtrArray *
mesh_version_file_requires (MeshVersionFile *file)
{
  return file->requires;
}
GPtrArray *
mesh_version_file_conflicts (MeshVersionFile *file)
{
  return file->conflicts;
}
GPtrArray *
mesh_version_file_warnings (MeshVersionFile *file)
{
  return file->warnings;
}

const gchar *
mesh_version_file_string (MeshVersionFile *file, const gchar *key)
{
  const gchar *value = mesh_json_require_string (json_object_get_member (file->document, key), key, NULL);
  return value ? value : "";
}

const GPtrArray *
mesh_version_file_libraries (MeshVersionFile *file, MeshVersionLibraryKind kind)
{
  g_return_val_if_fail ((guint) kind < G_N_ELEMENTS (file->libraries), NULL);
  return file->libraries[kind];
}

MeshLibrary *
mesh_version_file_main_jar (MeshVersionFile *file)
{
  return file->main_jar;
}

const MeshMojangDownloadInfo *
mesh_version_file_asset_index (MeshVersionFile *file)
{
  return file->asset_index;
}

const MeshMojangDownloadInfo *
mesh_version_file_download (MeshVersionFile *file, const gchar *key)
{
  return g_hash_table_lookup (file->downloads, key);
}

GDateTime *
mesh_version_file_time (MeshVersionFile *file, const gchar *key)
{
  return mesh_json_require_time (json_object_get_member (file->document, key), key, FALSE, NULL);
}
