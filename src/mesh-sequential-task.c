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

#include "mesh-sequential-task.h"

struct _MeshSequentialTask
{
  MeshTask parent;
  GPtrArray *children;
  guint position;
  MeshTask *active;
};
G_DEFINE_TYPE (MeshSequentialTask, mesh_sequential_task, MESH_TYPE_TASK)

static void next (MeshSequentialTask *sequence);

static void
finished (MeshTask *child, MeshSequentialTask *sequence)
{
  g_signal_handlers_disconnect_by_data (child, sequence);
  sequence->active = NULL;
  mesh_task_report_step (MESH_TASK (sequence), child);
  if (mesh_task_state (child) == MESH_TASK_SUCCEEDED)
    next (sequence);
  else
    mesh_task_fail (MESH_TASK (sequence), mesh_task_error (child));
}

static void
forward_progress (MeshTask *child, gint64 current, gint64 total, MeshSequentialTask *sequence)
{
  mesh_task_set_progress (MESH_TASK (sequence), current, total);
  mesh_task_report_step (MESH_TASK (sequence), child);
}

static void
next (MeshSequentialTask *sequence)
{
  if (sequence->position == sequence->children->len)
    {
      mesh_task_succeed (MESH_TASK (sequence));
      return;
    }
  MeshTask *child = sequence->children->pdata[sequence->position++];
  sequence->active = child;
  g_signal_connect_object (child, "finished", G_CALLBACK (finished), sequence, G_CONNECT_DEFAULT);
  g_signal_connect_object (child, "progress", G_CALLBACK (forward_progress), sequence, G_CONNECT_DEFAULT);
  g_signal_connect_object (child, "status", G_CALLBACK (mesh_task_set_status), sequence, G_CONNECT_SWAPPED);
  g_signal_connect_object (child, "details", G_CALLBACK (mesh_task_set_details), sequence, G_CONNECT_SWAPPED);
  g_signal_connect_object (child, "step-progress", G_CALLBACK (mesh_task_update_step), sequence, G_CONNECT_SWAPPED);
  if (!mesh_task_start (child))
    {
      g_signal_handlers_disconnect_by_data (child, sequence);
      sequence->active = NULL;
      mesh_task_fail_message (MESH_TASK (sequence), "Could not start child task");
    }
}

static void
execute (MeshTask *task)
{
  MeshSequentialTask *sequence = MESH_SEQUENTIAL_TASK (task);
  sequence->position = 0;
  next (sequence);
}
static gboolean
can_abort (MeshTask *task)
{
  MeshTask *active = MESH_SEQUENTIAL_TASK (task)->active;
  return active && mesh_task_can_abort (active);
}
static gboolean
abort_sequence (MeshTask *task)
{
  return mesh_task_abort (MESH_SEQUENTIAL_TASK (task)->active);
}
static void
mesh_sequential_task_finalize (GObject *object)
{
  g_ptr_array_unref (MESH_SEQUENTIAL_TASK (object)->children);
  G_OBJECT_CLASS (mesh_sequential_task_parent_class)->finalize (object);
}
static void
mesh_sequential_task_class_init (MeshSequentialTaskClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = mesh_sequential_task_finalize;
  MeshTaskClass *task = MESH_TASK_CLASS (klass);
  task->execute = execute;
  task->can_abort = can_abort;
  task->abort = abort_sequence;
}
static void
mesh_sequential_task_init (MeshSequentialTask *sequence)
{
  sequence->children = g_ptr_array_new_with_free_func (g_object_unref);
}
MeshSequentialTask *
mesh_sequential_task_new (void)
{
  return g_object_new (MESH_TYPE_SEQUENTIAL_TASK, NULL);
}
gboolean
mesh_sequential_task_add (MeshSequentialTask *sequence, MeshTask *child)
{
  if (mesh_task_state (MESH_TASK (sequence)) == MESH_TASK_RUNNING || MESH_TASK (sequence) == child)
    return FALSE;
  g_ptr_array_add (sequence->children, g_object_ref (child));
  return TRUE;
}
