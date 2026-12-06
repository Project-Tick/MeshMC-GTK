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

#include "mesh-print-instance-info.h"

#include "mesh-launch-task.h"
#include "mesh-minecraft-instance.h"

static void
execute (MeshLaunchStep *step, gpointer data)
{
  (void) data;
  MeshLaunchTask *launch = mesh_launch_step_owner (step);
  MeshInstance *instance = mesh_launch_task_instance (launch);
  MeshMinecraftInstance *minecraft = MESH_MINECRAFT_INSTANCE (instance);
  g_autoptr (GError) error = NULL;
  g_autoptr (MeshLaunchProfile) profile = mesh_minecraft_instance_build_profile (minecraft, &error);
  if (!profile)
    {
      mesh_task_fail (MESH_TASK (step), error);
      return;
    }

#ifdef __linux__
  g_autofree gchar *cpu_info = NULL;
  if (g_file_get_contents ("/proc/cpuinfo", &cpu_info, NULL, NULL))
    {
      g_auto (GStrv) lines = g_strsplit (cpu_info, "\n", -1);
      for (guint i = 0; lines[i]; ++i)
        if (g_str_has_prefix (lines[i], "model name"))
          {
            mesh_launch_step_log (step, MESH_LOG_LAUNCHER, lines[i]);
            break;
          }
    }
#endif
  g_autofree gchar *main_class = g_strdup_printf ("Main class: %s", mesh_launch_profile_string (profile, "mainClass"));
  mesh_launch_step_log (step, MESH_LOG_LAUNCHER, main_class);
  g_autofree gchar *native_path = g_strdup_printf ("Native path: %s", mesh_launch_task_native_directory (launch));
  mesh_launch_step_log (step, MESH_LOG_LAUNCHER, native_path);
  g_auto (GStrv) traits = mesh_launch_profile_traits (profile);
  mesh_launch_step_log_lines (step, MESH_LOG_LAUNCHER, (const gchar *const *) traits);
  const GPtrArray *warnings = mesh_launch_profile_warnings (profile);
  for (guint i = 0; i < warnings->len; ++i)
    mesh_launch_step_log (step, MESH_LOG_WARNING, warnings->pdata[i]);
  mesh_task_succeed (MESH_TASK (step));
}

MeshLaunchStep *
mesh_print_instance_info_step_new (void)
{
  const MeshLaunchStepOps ops = { .execute = execute };
  return mesh_launch_step_new (&ops, NULL, NULL);
}
