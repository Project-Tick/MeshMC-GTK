#include "BuildConfig.h"
#include "modplatform/atlauncher/ATLPackIndex.h"
#include "ui/pages/modplatform/atlauncher/AtlPages.h"

GPtrArray *
mesh_atl_list_model_parse (GBytes *bytes, GError **error)
{
  g_autoptr (JsonNode) document = mesh_json_parse (bytes, TRUE, error);
  JsonArray *array = document ? mesh_json_require_array (document, "ATLauncher catalogue", error) : NULL;
  if (!array)
    return NULL;
  GPtrArray *packs = g_ptr_array_new_with_free_func (g_object_unref);
  for (guint i = 0; i < json_array_get_length (array); ++i)
    {
      JsonObject *object = mesh_json_require_object (json_array_get_element (array, i), "ATLauncher pack", NULL);
      MeshAtlPack *pack = object ? mesh_atl_index_parse_pack (object, NULL) : NULL;
      const gchar *type = object ? json_object_get_string_member_with_default (object, "type", "public") : "";
      if (!pack || !pack->versions->len || pack->private_pack || pack->system || g_ascii_strcasecmp (type, "public"))
        {
          if (pack)
            mesh_atl_pack_free (pack);
          continue;
        }
      g_autofree gchar *key = g_ascii_strdown (pack->safe_name, -1);
      g_autofree gchar *icon = *key ? g_strconcat (mesh_build_config.atl_download_server_url, "launcher/images/", key, ".png", NULL) : NULL;
      const MeshContentProjectInfo info = { .id = pack->safe_name, .name = pack->name, .description = pack->description, .icon = icon };
      MeshContentProject *row = mesh_content_project_new (&info);
      g_object_set_data_full (G_OBJECT (row), "mesh-atl-pack", pack, (GDestroyNotify) mesh_atl_pack_free);
      g_ptr_array_add (packs, row);
    }
  return packs;
}
