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

#include "mesh-assets-utils.h"
#include "mesh-config.h"

#include "mesh-json-format.h"

typedef struct
{
  gchar *name;
  gchar *hash;
  gint64 size;
} Asset;

struct _MeshAssetsIndex
{
  GPtrArray *objects;
  gboolean virtual_assets;
  gboolean map_to_resources;
};

static void
asset_free (gpointer data)
{
  Asset *asset = data;
  g_free (asset->name);
  g_free (asset->hash);
  g_free (asset);
}

static gboolean
safe_asset_name (const gchar *name)
{
  g_auto (GStrv) segments = g_strsplit (name, "/", -1);
  if (!segments[0])
    return FALSE;
  for (guint i = 0; segments[i]; ++i)
    if (!mesh_meta_valid_segment (segments[i]))
      return FALSE;
  return TRUE;
}

static gboolean
read_flag (JsonObject *object, const gchar *key, gboolean *value, GError **error)
{
  JsonNode *node = json_object_get_member (object, key);
  return !node || mesh_json_require_boolean (node, key, value, error);
}

MeshAssetsIndex *
mesh_assets_index_parse (GBytes *bytes, GError **error)
{
  g_autoptr (JsonNode) node = mesh_json_parse (bytes, TRUE, error);
  if (!node)
    return NULL;
  JsonObject *root = mesh_json_require_object (node, "Assets index", error);
  if (!root)
    return NULL;
  JsonObject *objects = mesh_json_require_object (json_object_get_member (root, "objects"), "objects", error);
  if (!objects)
    return NULL;
  g_autoptr (MeshAssetsIndex) index = g_new0 (MeshAssetsIndex, 1);
  index->objects = g_ptr_array_new_with_free_func (asset_free);
  if (!read_flag (root, "virtual", &index->virtual_assets, error) ||
      !read_flag (root, "map_to_resources", &index->map_to_resources, error))
    return NULL;
  const gchar *name;
  JsonNode *value;
  JsonObjectIter iter;
  json_object_iter_init (&iter, objects);
  while (json_object_iter_next (&iter, &name, &value))
    {
      if (!safe_asset_name (name))
        {
          g_set_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "Invalid asset name: %s", name);
          return NULL;
        }
      JsonObject *object = mesh_json_require_object (value, name, error);
      if (!object)
        return NULL;
      JsonNode *hash_node = json_object_get_member (object, "hash");
      g_autoptr (GBytes) hash = mesh_json_require_hex (hash_node, "Asset hash", 20, error);
      if (!hash)
        return NULL;
      JsonNode *size_node = json_object_get_member (object, "size");
      gint64 size = -1;
      if (size_node && !mesh_json_require_integer (size_node, "Asset size", 0, G_MAXINT64, &size, error))
        return NULL;
      Asset *asset = g_new0 (Asset, 1);
      asset->name = g_strdup (name);
      asset->hash = g_ascii_strdown (json_node_get_string (hash_node), -1);
      asset->size = size;
      g_ptr_array_add (index->objects, asset);
    }
  return g_steal_pointer (&index);
}

gchar *
mesh_assets_index_path (const gchar *root, const gchar *id, GError **error)
{
  if (!mesh_meta_valid_segment (id))
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "Invalid assets index ID");
      return NULL;
    }
  g_autofree gchar *file = g_strconcat (id, ".json", NULL);
  return g_build_filename (root, "indexes", file, NULL);
}

MeshAssetsIndex *
mesh_assets_index_read (const gchar *root, const gchar *id, GError **error)
{
  g_autofree gchar *path = mesh_assets_index_path (root, id, error);
  if (!path)
    return NULL;
  g_autoptr (GFile) file = g_file_new_for_path (path);
  g_autoptr (GBytes) bytes = mesh_fs_read_limited (file, 64 * 1024 * 1024, NULL, error);
  return bytes ? mesh_assets_index_parse (bytes, error) : NULL;
}

void
mesh_assets_index_free (MeshAssetsIndex *index)
{
  g_ptr_array_unref (index->objects);
  g_free (index);
}

static gchar *
object_path (const gchar *root, const Asset *asset)
{
  gchar prefix[] = { asset->hash[0], asset->hash[1], 0 };
  return g_build_filename (root, "objects", prefix, asset->hash, NULL);
}

gchar *
mesh_assets_game_path (const MeshAssetsIndex *index, const gchar *root, const gchar *id, const gchar *resources)
{
  if (index && !index->virtual_assets && index->map_to_resources)
    return g_strdup (resources);
  return mesh_meta_valid_segment (id) ? g_build_filename (root, "virtual", id, NULL) : NULL;
}

gboolean
mesh_assets_reconstruct (const MeshAssetsIndex *index, const gchar *root, const gchar *id, const gchar *resources, GCancellable *cancellable, GError **error)
{
  if (!index->virtual_assets && !index->map_to_resources)
    return TRUE;
  g_autofree gchar *destination = mesh_assets_game_path (index, root, id, resources);
  if (!destination)
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT, "Missing destination for Minecraft assets");
      return FALSE;
    }
  for (guint i = 0; i < index->objects->len; ++i)
    {
      if (g_cancellable_set_error_if_cancelled (cancellable, error))
        return FALSE;
      const Asset *asset = index->objects->pdata[i];
      g_autofree gchar *source = object_path (root, asset);
      g_autofree gchar *path = mesh_fs_path_inside (destination, asset->name);
      if (!path)
        return FALSE;
      if (!g_file_test (source, G_FILE_TEST_IS_REGULAR) || g_file_test (path, G_FILE_TEST_EXISTS))
        continue;
      if (!mesh_fs_ensure_parent (path, error))
        return FALSE;
      g_autoptr (GFile) src = g_file_new_for_path (source);
      g_autoptr (GFile) dst = g_file_new_for_path (path);
      g_autoptr (GError) copy_error = NULL;
      if (!g_file_copy (src, dst, G_FILE_COPY_NONE, cancellable, NULL, NULL, &copy_error) &&
          !g_error_matches (copy_error, G_IO_ERROR, G_IO_ERROR_EXISTS))
        {
          g_propagate_error (error, g_steal_pointer (&copy_error));
          return FALSE;
        }
    }
  return TRUE;
}

#ifdef MESH_MINECRAFT_HTTP
GPtrArray *
mesh_assets_downloads (const MeshAssetsIndex *index, const gchar *root, const gchar *repository, SoupSession *session)
{
  GPtrArray *actions = g_ptr_array_new_with_free_func (g_object_unref);
  g_autoptr (GHashTable) hashes = g_hash_table_new (g_str_hash, g_str_equal);
  const gchar *base = repository ? repository : mesh_build_config.resource_base;
  for (guint i = 0; i < index->objects->len; ++i)
    {
      const Asset *asset = index->objects->pdata[i];
      if (!g_hash_table_add (hashes, asset->hash))
        continue;
      g_autofree gchar *path = object_path (root, asset);
      g_autoptr (GFile) file = g_file_new_for_path (path);
      g_autoptr (GFileInfo) info = g_file_query_info (file, "standard::type,standard::size", G_FILE_QUERY_INFO_NOFOLLOW_SYMLINKS, NULL, NULL);
      if (info && g_file_info_get_file_type (info) == G_FILE_TYPE_REGULAR &&
          (asset->size < 0 || asset->size == g_file_info_get_size (info)))
        continue;
      g_autofree gchar *uri = g_strdup_printf ("%s%s%.2s/%s", base, g_str_has_suffix (base, "/") ? "" : "/", asset->hash, asset->hash);
      MeshDownloadOptions options = {
        .uri = uri,
        .destination = path,
        .validation = {
            .algorithm = G_CHECKSUM_SHA1,
            .expected_digest = asset->hash,
            .require_exact_size = asset->size >= 0,
            .maximum_size = asset->size >= 0 ? (guint64) asset->size : 0,
        },
      };
      g_ptr_array_add (actions, mesh_download_new (session, &options));
    }
  return actions;
}
#endif
