#include "ReconstructAssets.h"

#include "launch/LaunchTask.h"
#include "minecraft/AssetsUtils.h"
#include "minecraft/MinecraftInstance.h"

static void
execute (MeshLaunchStep *step, gpointer data)
{
  (void) data;
  MeshMinecraftInstance *instance = MESH_MINECRAFT_INSTANCE (mesh_launch_task_instance (mesh_launch_step_owner (step)));
  g_autoptr (GError) error = NULL;
  g_autoptr (MeshLaunchProfile) profile = mesh_minecraft_instance_build_profile (instance, &error);
  if (!profile)
    {
      mesh_task_fail (MESH_TASK (step), error);
      return;
    }
  const gchar *root = mesh_minecraft_instance_path (instance, MESH_MINECRAFT_ASSETS);
  const gchar *id = mesh_mojang_asset_index_id (mesh_launch_profile_assets (profile));
  g_autoptr (MeshAssetsIndex) index = mesh_assets_index_read (root, id, &error);
  if (!index || !mesh_assets_reconstruct (index, root, id, mesh_minecraft_instance_path (instance, MESH_MINECRAFT_RESOURCES),
                                          mesh_task_cancellable (MESH_TASK (step)), &error))
    mesh_launch_step_log (step, MESH_LOG_WARNING, error ? error->message : "Could not reconstruct Minecraft assets");
  mesh_task_succeed (MESH_TASK (step));
}

MeshLaunchStep *
mesh_reconstruct_assets_step_new (void)
{
  const MeshLaunchStepOps ops = { .execute = execute };
  return mesh_launch_step_new (&ops, NULL, NULL);
}
