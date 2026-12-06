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

#include "mesh-launch-step.h"
#include "mesh-launch-task.h"

struct _MeshLaunchStep
{
  MeshTask parent;
  MeshLaunchTask *owner;
  MeshLaunchStepOps ops;
  gpointer data;
  GDestroyNotify destroy;
};

G_DEFINE_TYPE (MeshLaunchStep, mesh_launch_step, MESH_TYPE_TASK)

static void
execute (MeshTask *task)
{
  MeshLaunchStep *step = MESH_LAUNCH_STEP (task);
  if (step->owner && step->ops.execute)
    step->ops.execute (step, step->data);
  else
    mesh_task_fail_message (task, "Launch step is missing its owner or implementation");
}

static gboolean
can_abort (MeshTask *task)
{
  MeshLaunchStep *step = MESH_LAUNCH_STEP (task);
  return !step->ops.can_abort || step->ops.can_abort (step, step->data);
}

static gboolean
abort_step (MeshTask *task)
{
  MeshLaunchStep *step = MESH_LAUNCH_STEP (task);
  if (step->ops.abort)
    return step->ops.abort (step, step->data);
  g_cancellable_cancel (mesh_task_cancellable (task));
  if (!step->ops.can_abort)
    mesh_task_aborted (task);
  return TRUE;
}

static void
mesh_launch_step_finalize (GObject *object)
{
  MeshLaunchStep *step = MESH_LAUNCH_STEP (object);
  if (step->owner)
    g_object_remove_weak_pointer (G_OBJECT (step->owner), (gpointer *) &step->owner);
  if (step->destroy)
    step->destroy (step->data);
  G_OBJECT_CLASS (mesh_launch_step_parent_class)->finalize (object);
}

static void
mesh_launch_step_class_init (MeshLaunchStepClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = mesh_launch_step_finalize;
  MeshTaskClass *task = MESH_TASK_CLASS (klass);
  task->execute = execute;
  task->can_abort = can_abort;
  task->abort = abort_step;
}

static void
mesh_launch_step_init (MeshLaunchStep *step)
{
  (void) step;
}
MeshLaunchStep *
mesh_launch_step_new (const MeshLaunchStepOps *ops, gpointer data, GDestroyNotify destroy)
{
  MeshLaunchStep *step = g_object_new (MESH_TYPE_LAUNCH_STEP, NULL);
  step->ops = *ops;
  step->data = data;
  step->destroy = destroy;
  return step;
}

MeshLaunchTask *
mesh_launch_step_owner (MeshLaunchStep *step)
{
  return step->owner;
}

gboolean
mesh_launch_step_bind (MeshLaunchStep *step, MeshLaunchTask *owner)
{
  if (step->owner)
    return FALSE;
  step->owner = owner;
  g_object_add_weak_pointer (G_OBJECT (owner), (gpointer *) &step->owner);
  return TRUE;
}

void
mesh_launch_step_proceed (MeshLaunchStep *step)
{
  if (step->ops.proceed)
    step->ops.proceed (step, step->data);
}
void
mesh_launch_step_cleanup (MeshLaunchStep *step)
{
  if (step->ops.cleanup)
    step->ops.cleanup (step, step->data);
}
void
mesh_launch_step_log (MeshLaunchStep *step, MeshLogLevel level, const gchar *text)
{
  if (step->owner)
    mesh_launch_task_log (step->owner, level, text);
}
void
mesh_launch_step_log_lines (MeshLaunchStep *step, MeshLogLevel level, const gchar *const *lines)
{
  for (; lines && *lines; ++lines)
    mesh_launch_step_log (step, level, *lines);
}
void
mesh_launch_step_ready (MeshLaunchStep *step)
{
  if (step->owner)
    mesh_launch_task_wait (step->owner, step, NULL);
}
void
mesh_launch_step_request_progress (MeshLaunchStep *step, MeshTask *child)
{
  if (step->owner)
    mesh_launch_task_wait (step->owner, step, child);
}
