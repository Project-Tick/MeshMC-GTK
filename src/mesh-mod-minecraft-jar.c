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

#include "mesh-mod-minecraft-jar.h"

#include "mesh-launch-task.h"
#include "mesh-minecraft-instance.h"
#include "mesh-zip.h"

static void
execute (MeshLaunchStep *step, gpointer data)
{
  gboolean *created = data;
  MeshMinecraftInstance *instance = MESH_MINECRAFT_INSTANCE (mesh_launch_task_instance (mesh_launch_step_owner (step)));
  MeshTask *task = MESH_TASK (step);
  g_autoptr (GError) error = NULL;
  g_autoptr (MeshLaunchProfile) profile = mesh_minecraft_instance_build_profile (instance, &error);
  if (!profile)
    {
      mesh_task_fail (task, error);
      return;
    }
  const GPtrArray *jar_mods = mesh_launch_profile_libraries (profile, MESH_VERSION_JAR_MODS);
  if (!jar_mods->len)
    {
      mesh_task_succeed (task);
      return;
    }
  MeshLibrary *main = mesh_launch_profile_main_jar (profile);
  const gchar *shared = mesh_minecraft_instance_path (instance, MESH_MINECRAFT_SHARED_LIBRARIES);
  const gchar *local = mesh_minecraft_instance_path (instance, MESH_MINECRAFT_LOCAL_LIBRARIES);
  const gchar *mod_directory = mesh_minecraft_instance_path (instance, MESH_MINECRAFT_JAR_MODS);
  const MeshOpSys system = mesh_minecraft_instance_rule_system (instance);
  g_autoptr (GPtrArray) originals = main ? mesh_library_files (main, system, shared, local) : NULL;
  if (!originals || !originals->len)
    {
      mesh_task_fail_message (task, "No Minecraft JAR is available for modding");
      return;
    }
  g_autoptr (GPtrArray) paths = g_ptr_array_new_with_free_func (g_free);
  g_autoptr (GArray) mods = g_array_new (FALSE, FALSE, sizeof (MeshJarMod));
  for (guint i = 0; i < jar_mods->len; ++i)
    {
      g_autoptr (GPtrArray) files = mesh_library_files (jar_mods->pdata[i], system, shared, mod_directory);
      for (guint j = 0; j < files->len; ++j)
        {
          const MeshLibraryFile *file = files->pdata[j];
          gchar *path = g_strdup (file->path);
          g_ptr_array_add (paths, path);
          MeshJarMod mod = { .path = path, .kind = MESH_JAR_MOD_ZIP, .enabled = TRUE };
          g_array_append_val (mods, mod);
        }
    }
  const MeshLibraryFile *source = originals->pdata[0];
  g_autofree gchar *output = g_build_filename (mesh_minecraft_instance_path (instance, MESH_MINECRAFT_BIN), "minecraft.jar", NULL);
  if (!mesh_zip_create_modded_jar (source->path, output, (MeshJarMod *) mods->data, mods->len, &error))
    mesh_task_fail (task, error);
  else
    {
      *created = TRUE;
      mesh_task_succeed (task);
    }
}

static void
cleanup (MeshLaunchStep *step, gpointer data)
{
  gboolean *created = data;
  if (!*created)
    return;
  MeshMinecraftInstance *instance = MESH_MINECRAFT_INSTANCE (mesh_launch_task_instance (mesh_launch_step_owner (step)));
  g_autofree gchar *output = g_build_filename (mesh_minecraft_instance_path (instance, MESH_MINECRAFT_BIN), "minecraft.jar", NULL);
  mesh_fs_remove (output, NULL);
  *created = FALSE;
}

MeshLaunchStep *
mesh_mod_minecraft_jar_step_new (void)
{
  const MeshLaunchStepOps ops = { .execute = execute, .cleanup = cleanup };
  return mesh_launch_step_new (&ops, g_new0 (gboolean, 1), g_free);
}
