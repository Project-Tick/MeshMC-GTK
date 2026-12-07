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

#include "mesh-update.h"
#include "mesh-i18n.h"
#include "mesh-launch-task.h"

typedef struct
{
  MeshNetMode mode;
  MeshTask *child;
} Update;

static void
free_update (gpointer data)
{
  Update *update = data;
  g_clear_object (&update->child);
  g_free (update);
}
static void
cleanup (MeshLaunchStep *step, gpointer data)
{
  Update *update = data;
  if (update->child)
    g_signal_handlers_disconnect_by_data (update->child, step);
  g_clear_object (&update->child);
}
static void
child_finished (MeshTask *child, MeshLaunchStep *step)
{
  if (mesh_task_state (child) == MESH_TASK_SUCCEEDED)
    mesh_task_succeed (MESH_TASK (step));
  else if (mesh_task_state (child) == MESH_TASK_ABORTED)
    mesh_task_aborted (MESH_TASK (step));
  else
    {
      const GError *error = mesh_task_error (child);
      g_autofree gchar *message = mesh_format (C_ ("Update|", "Instance update failed because: %1\n\n"), (const gchar *const[]){ error->message, NULL });
      mesh_launch_step_log (step, MESH_LOG_FATAL, message);
      mesh_task_fail_message (MESH_TASK (step), message);
    }
}

static void
execute (MeshLaunchStep *step, gpointer data)
{
  Update *update = data;
  MeshInstance *instance = mesh_launch_task_instance (mesh_launch_step_owner (step));
  g_autoptr (MeshTask) child = mesh_instance_create_update_task (instance, update->mode == MESH_NET_ONLINE);
  if (!child)
    {
      mesh_task_succeed (MESH_TASK (step));
      return;
    }
  update->child = g_steal_pointer (&child);
  g_signal_connect_object (update->child, "finished", G_CALLBACK (child_finished), step, G_CONNECT_DEFAULT);
  g_signal_connect_object (update->child, "progress", G_CALLBACK (mesh_task_set_progress), step, G_CONNECT_SWAPPED);
  g_signal_connect_object (update->child, "status", G_CALLBACK (mesh_task_set_status), step, G_CONNECT_SWAPPED);
  g_signal_connect_object (update->child, "details", G_CALLBACK (mesh_task_set_details), step, G_CONNECT_SWAPPED);
  g_signal_connect_object (update->child, "step-progress", G_CALLBACK (mesh_task_update_step), step, G_CONNECT_SWAPPED);
  mesh_launch_step_request_progress (step, update->child);
}

static void
proceed (MeshLaunchStep *step, gpointer data)
{
  Update *update = data;
  if (update->child && !mesh_task_start (update->child) && mesh_task_state (update->child) != MESH_TASK_RUNNING)
    mesh_task_fail_message (MESH_TASK (step), "Could not start instance update");
}

static gboolean
can_abort (MeshLaunchStep *step, gpointer data)
{
  (void) step;
  Update *update = data;
  return !update->child || mesh_task_state (update->child) != MESH_TASK_RUNNING ||
         mesh_task_can_abort (update->child);
}

static gboolean
abort_step (MeshLaunchStep *step, gpointer data)
{
  Update *update = data;
  if (update->child && mesh_task_state (update->child) == MESH_TASK_RUNNING)
    return mesh_task_abort (update->child);
  mesh_task_aborted (MESH_TASK (step));
  return TRUE;
}

MeshLaunchStep *
mesh_launch_update_step_new (MeshNetMode mode)
{
  Update *update = g_new0 (Update, 1);
  update->mode = mode;
  const MeshLaunchStepOps ops = { .execute = execute, .proceed = proceed, .can_abort = can_abort, .abort = abort_step, .cleanup = cleanup };
  return mesh_launch_step_new (&ops, update, free_update);
}
