#include "mesh-texturepack-folder-model.h"

MeshModFolder *
mesh_texture_pack_folder_new (const gchar *directory)
{
  return mesh_mod_folder_new (directory, MESH_MOD_FOLDER_TEXTURES);
}
