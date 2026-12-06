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

#include "mesh-reconstruct-assets.h"

#include "mesh-assets-utils.h"
#include "mesh-launch-task.h"
#include "mesh-minecraft-instance.h"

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
