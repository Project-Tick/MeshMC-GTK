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

#include "mesh-file-resolving-task.h"
#include "mesh-flame-api.h"
#include "mesh-flame-content-model.h"

static const gchar *
project_folder (const gchar *project, GCancellable *cancel)
{
  g_autofree gchar *uri = mesh_curseforge_project_uri (project);
  g_autoptr (GBytes) bytes = mesh_pack_fetch_bytes (uri, TRUE, cancel, NULL);
  g_autoptr (JsonNode) root = bytes ? mesh_json_parse (bytes, TRUE, NULL) : NULL;
  JsonObject *response = root ? mesh_json_require_object (root, "CurseForge project reply", NULL) : NULL;
  JsonObject *record = response ? mesh_json_require_object (json_object_get_member (response, "data"), "CurseForge project", NULL) : NULL;
  gint64 type = record ? json_object_get_int_member_with_default (record, "classId", 0) : 0;
  switch (type)
    {
    case 12:
      return "resourcepacks";
    case 6552:
      return "shaderpacks";
    case 6945:
      return "datapacks";
    default:
      return "mods";
    }
}

MeshDownloadItem *
mesh_flame_resolve_file (const MeshFlameManifestFile *file, gchar **folder, GCancellable *cancel, GError **error)
{
  g_autofree gchar *url = mesh_curseforge_file_uri (file->project, file->file);
  g_autoptr (GBytes) bytes = mesh_pack_fetch_bytes (url, TRUE, cancel, error);
  g_autoptr (JsonNode) root = bytes ? mesh_json_parse (bytes, TRUE, error) : NULL;
  JsonObject *response = root ? mesh_json_require_object (root, "CurseForge file reply", error) : NULL;
  if (!response)
    return NULL;
  JsonObject *record = response;
  if (json_object_has_member (response, "data"))
    record = mesh_json_require_object (json_object_get_member (response, "data"), "CurseForge file", error);
  if (!record)
    return NULL;
  const MeshContentProjectInfo project = { .id = file->project };
  MeshDownloadItem *result = mesh_curseforge_parse_version (record, &project);
  if (result && g_strcmp0 (result->origin->version_id, file->file) != 0)
    g_clear_pointer (&result, mesh_download_item_free);
  if (!result)
    g_set_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "Incomplete CurseForge file %s/%s", file->project, file->file);
  else if (folder)
    {
      JsonObject *project_info = mesh_json_require_object (json_object_get_member (record, "_Project"), "CurseForge project hints", NULL);
      const gchar *path = project_info ? json_object_get_string_member_with_default (project_info, "Path", NULL) : NULL;
      *folder = g_strdup (path && *path ? path : project_folder (file->project, cancel));
    }
  return result;
}
