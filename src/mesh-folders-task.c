#include "mesh-folders-task.h"

gboolean
mesh_minecraft_ensure_game_directory (const gchar *directory, GError **error)
{
  return mesh_fs_ensure_directory (directory, error);
}
