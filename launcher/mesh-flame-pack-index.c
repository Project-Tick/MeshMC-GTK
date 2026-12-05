#include "mesh-flame-pack-index.h"
#include "mesh-flame-content-model.h"

MeshContentProject *
mesh_flame_index_pack (JsonObject *object)
{
  gint64 standard = json_object_get_int_member_with_default (object, "mainFileId", 0);
  if (!standard)
    standard = json_object_get_int_member_with_default (object, "defaultFileId", 0);
  JsonArray *files = mesh_json_require_array (json_object_get_member (object, "latestFiles"), "pack latest files", NULL);
  for (guint i = 0; standard > 0 && files && i < json_array_get_length (files); ++i)
    {
      JsonObject *file = mesh_json_require_object (json_array_get_element (files, i), "pack file", NULL);
      if (!file || json_object_get_int_member_with_default (file, "id", 0) != standard)
        continue;
      JsonNode *versions = json_object_get_member (file, "gameVersions");
      if (!versions)
        versions = json_object_get_member (file, "gameVersion");
      JsonArray *games = mesh_json_require_array (versions, "game versions", NULL);
      if (games && json_array_get_length (games))
        return mesh_curseforge_parse_project (object);
    }
  return NULL;
}

GPtrArray *
mesh_flame_index_versions (GBytes *bytes, GError **error)
{
  return mesh_managed_pack_versions_parse (MESH_CONTENT_CURSEFORGE, bytes, error);
}
