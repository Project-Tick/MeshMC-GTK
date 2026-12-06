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

#include "mesh-mojang-download-info.h"

#include "mesh-json-format.h"
#include "mesh-json.h"

struct _MeshMojangDownloadInfo
{
  gchar *uri;
  gchar *sha1;
  gint64 size;
  gchar *asset_id;
  gint64 total_size;
};

MeshMojangDownloadInfo *
mesh_mojang_download_read (JsonObject *object, GError **error)
{
  JsonNode *path = json_object_get_member (object, "path");
  if (path && !mesh_json_require_string (path, "path", error))
    return NULL;
  const gchar *sha1 = mesh_json_require_string (json_object_get_member (object, "sha1"), "sha1", error);
  if (!sha1)
    return NULL;
  const gchar *uri = mesh_json_require_string (json_object_get_member (object, "url"), "url", error);
  gint64 size;
  if (!uri || !mesh_json_require_integer (json_object_get_member (object, "size"), "size", 0, G_MAXINT64, &size, error))
    return NULL;

  MeshMojangDownloadInfo *info = g_new0 (MeshMojangDownloadInfo, 1);
  info->uri = g_strdup (uri);
  info->sha1 = g_strdup (sha1);
  info->size = size;
  info->total_size = -1;
  return info;
}

MeshMojangDownloadInfo *
mesh_mojang_asset_index_read (JsonObject *object, GError **error)
{
  g_autoptr (MeshMojangDownloadInfo) info = mesh_mojang_download_read (object, error);
  if (!info || !mesh_json_require_integer (json_object_get_member (object, "totalSize"), "totalSize", 0, G_MAXINT64, &info->total_size, error))
    return NULL;
  const gchar *id = mesh_json_require_string (json_object_get_member (object, "id"), "Asset index ID", error);
  if (!id)
    return NULL;
  if (!mesh_meta_valid_segment (id))
    {
      g_set_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "Invalid asset index ID: %s", id);
      return NULL;
    }
  info->asset_id = g_strdup (id);
  return g_steal_pointer (&info);
}

MeshMojangDownloadInfo *
mesh_mojang_asset_index_legacy (const gchar *id)
{
  g_return_val_if_fail (mesh_meta_valid_segment (id), NULL);
  MeshMojangDownloadInfo *info = g_new0 (MeshMojangDownloadInfo, 1);
  info->asset_id = g_strdup (id);
  info->size = -1;
  info->total_size = -1;
  if (g_str_equal (id, "legacy"))
    info->uri = g_strdup ("https://launchermeta.mojang.com/mc/assets/legacy/c0fd82e8ce9fbc93119e40d96d5a4e62cfa3f729/legacy.json");
  else
    {
      g_autofree gchar *encoded_id = g_uri_escape_string (id, NULL, FALSE);
      info->uri = g_strconcat ("https://s3.amazonaws.com/Minecraft.Download/indexes/", encoded_id, ".json", NULL);
    }
  return info;
}

void
mesh_mojang_download_free (MeshMojangDownloadInfo *info)
{
  g_free (info->uri);
  g_free (info->sha1);
  g_free (info->asset_id);
  g_free (info);
}

const gchar *
mesh_mojang_download_uri (const MeshMojangDownloadInfo *info)
{
  return info->uri;
}

const gchar *
mesh_mojang_download_sha1 (const MeshMojangDownloadInfo *info)
{
  return info->sha1;
}

gint64
mesh_mojang_download_size (const MeshMojangDownloadInfo *info)
{
  return info->size;
}

const gchar *
mesh_mojang_asset_index_id (const MeshMojangDownloadInfo *info)
{
  return info->asset_id;
}

gint64
mesh_mojang_asset_index_total_size (const MeshMojangDownloadInfo *info)
{
  return info->total_size;
}
