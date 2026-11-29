#include "CreateGameFolders.h"

#include "launch/LaunchTask.h"
#include "minecraft/update/FoldersTask.h"

static void
execute (MeshLaunchStep *step, gpointer data)
{
  (void) data;
  MeshInstance *instance = mesh_launch_task_instance (mesh_launch_step_owner (step));
  const gchar *root = mesh_instance_path (instance, MESH_INSTANCE_GAME_ROOT);
  g_autoptr (GError) error = NULL;
  if (!mesh_minecraft_ensure_game_directory (root, &error))
    {
      mesh_task_fail (MESH_TASK (step), error);
      return;
    }
  g_autofree gchar *server_packs = g_build_filename (root, "server-resource-packs", NULL);
  if (!mesh_fs_ensure_directory (server_packs, &error))
    mesh_launch_step_log (step, MESH_LOG_WARNING, error->message);
  mesh_task_succeed (MESH_TASK (step));
}

MeshLaunchStep *
mesh_create_game_folders_step_new (void)
{
  const MeshLaunchStepOps ops = { .execute = execute };
  return mesh_launch_step_new (&ops, NULL, NULL);
}
