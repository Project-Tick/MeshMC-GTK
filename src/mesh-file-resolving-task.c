#include "mesh-file-resolving-task.h"
#include "mesh-flame-api.h"
#include "mesh-flame-content-model.h"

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
      const gchar *path = project_info ? json_object_get_string_member_with_default (project_info, "Path", "mods") : "mods";
      *folder = g_strdup (path);
    }
  return result;
}
