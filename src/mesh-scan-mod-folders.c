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

#include "mesh-scan-mod-folders.h"

#include "mesh-launch-task.h"
#include "mesh-minecraft-instance.h"

typedef struct
{
  guint pending;
} Scan;

static void
folder_loaded (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (MeshLaunchStep) step = data;
  MeshTask *task = MESH_TASK (step);
  g_autoptr (GError) error = NULL;
  if (!mesh_mod_folder_reload_finish (MESH_MOD_FOLDER (source), result, &error) &&
      !g_error_matches (error, G_IO_ERROR, G_IO_ERROR_CANCELLED))
    mesh_launch_step_log (step, MESH_LOG_WARNING, error->message);
  Scan *scan = g_object_get_data (G_OBJECT (step), "scan");
  if (--scan->pending != 0)
    return;
  if (g_cancellable_is_cancelled (mesh_task_cancellable (task)))
    mesh_task_aborted (task);
  else
    mesh_task_succeed (task);
}

static void
execute (MeshLaunchStep *step, gpointer data)
{
  Scan *scan = data;
  MeshMinecraftInstance *instance = MESH_MINECRAFT_INSTANCE (mesh_launch_task_instance (mesh_launch_step_owner (step)));
  const MeshMinecraftPath kinds[] = { MESH_MINECRAFT_MODS, MESH_MINECRAFT_CORE_MODS };
  scan->pending = G_N_ELEMENTS (kinds);
  for (guint i = 0; i < G_N_ELEMENTS (kinds); ++i)
    {
      MeshModFolder *folder = mesh_minecraft_instance_mods (instance, kinds[i]);
      mesh_mod_folder_reload_async (folder, mesh_task_cancellable (MESH_TASK (step)), folder_loaded, g_object_ref (step));
    }
}

static gboolean
abort_step (MeshLaunchStep *step, gpointer data)
{
  (void) data;
  g_cancellable_cancel (mesh_task_cancellable (MESH_TASK (step)));
  return TRUE;
}

MeshLaunchStep *
mesh_scan_mod_folders_step_new (void)
{
  Scan *scan = g_new0 (Scan, 1);
  const MeshLaunchStepOps ops = { .execute = execute, .abort = abort_step };
  MeshLaunchStep *step = mesh_launch_step_new (&ops, scan, g_free);
  g_object_set_data (G_OBJECT (step), "scan", scan);
  return step;
}
