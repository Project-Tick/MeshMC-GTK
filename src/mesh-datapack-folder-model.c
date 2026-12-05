#include "mesh-datapack-folder-model.h"

MeshModFolder *
mesh_datapack_folder_new (const gchar *directory)
{
  return mesh_mod_folder_new (directory, MESH_MOD_FOLDER_DATAPACKS);
}
