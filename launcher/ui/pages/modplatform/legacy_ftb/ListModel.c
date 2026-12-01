#include "Version.h"
#include "ui/pages/modplatform/legacy_ftb/FtbLegacyPages.h"

void
mesh_ftb_list_model_add (GListStore *rows, GPtrArray *packs)
{
  while (packs->len)
    {
      MeshFtbPack *pack = g_ptr_array_steal_index_fast (packs, packs->len - 1);
      const MeshContentProjectInfo info = { .id = pack->directory, .name = pack->name,
        .description = pack->description, .authors = pack->author };
      g_autoptr (MeshContentProject) row = mesh_content_project_new (&info);
      g_object_set_data_full (G_OBJECT (row), "mesh-ftb-pack", pack, (GDestroyNotify) mesh_ftb_pack_free);
      g_list_store_append (rows, row);
    }
}

gint
mesh_ftb_list_model_compare (gconstpointer left, gconstpointer right, gpointer sort)
{
  const MeshFtbPack *a = g_object_get_data (G_OBJECT ((gpointer) left), "mesh-ftb-pack");
  const MeshFtbPack *b = g_object_get_data (G_OBJECT ((gpointer) right), "mesh-ftb-pack");
  if (*(guint *) sort == 0)
    {
      gint order = mesh_version_compare (b->minecraft, a->minecraft);
      if (order)
        return order;
    }
  g_autofree gchar *a_key = g_utf8_collate_key_for_filename (a->name, -1);
  g_autofree gchar *b_key = g_utf8_collate_key_for_filename (b->name, -1);
  return strcmp (a_key, b_key);
}
