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

#include "mesh-task.h"
#include "mesh-strings.h"

typedef struct
{
  MeshTaskState state;
  GCancellable *cancellable;
  GError *error;
  gchar *id;
  gchar *status;
  gchar *details;
  GPtrArray *steps;
  GPtrArray *warnings;
  gint64 current;
  gint64 total;
  gboolean completing;
  gboolean has_steps;
} MeshTaskPrivate;

enum
{
  STARTED,
  FINISHED,
  SUCCEEDED,
  FAILED,
  PROGRESS,
  STATUS,
  DETAILS,
  STEP_PROGRESS,
  N_SIGNALS
};
static guint signals[N_SIGNALS];

G_DEFINE_ABSTRACT_TYPE_WITH_PRIVATE (MeshTask, mesh_task, G_TYPE_OBJECT)

static void
free_progress (gpointer data)
{
  MeshTaskStepProgress *step = data;
  g_free (step->id);
  g_free (step->status);
  g_free (step->details);
  g_free (step);
}

static void
mesh_task_finalize (GObject *object)
{
  MeshTaskPrivate *data = mesh_task_get_instance_private (MESH_TASK (object));
  g_clear_object (&data->cancellable);
  g_clear_error (&data->error);
  g_free (data->id);
  g_free (data->status);
  g_free (data->details);
  g_ptr_array_unref (data->steps);
  g_ptr_array_unref (data->warnings);
  G_OBJECT_CLASS (mesh_task_parent_class)->finalize (object);
}

static void
mesh_task_class_init (MeshTaskClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = mesh_task_finalize;
  const GType type = G_TYPE_FROM_CLASS (klass);
  signals[STARTED] = g_signal_new ("started", type, G_SIGNAL_RUN_LAST, 0, NULL, NULL, NULL, G_TYPE_NONE, 0);
  signals[FINISHED] = g_signal_new ("finished", type, G_SIGNAL_RUN_LAST, 0, NULL, NULL, NULL, G_TYPE_NONE, 0);
  signals[SUCCEEDED] = g_signal_new ("succeeded", type, G_SIGNAL_RUN_LAST, 0, NULL, NULL, NULL, G_TYPE_NONE, 0);
  signals[FAILED] = g_signal_new ("failed", type, G_SIGNAL_RUN_LAST, 0, NULL, NULL, NULL, G_TYPE_NONE, 1, G_TYPE_ERROR);
  signals[PROGRESS] = g_signal_new ("progress", type, G_SIGNAL_RUN_LAST, 0, NULL, NULL, NULL,
                                    G_TYPE_NONE, 2, G_TYPE_INT64, G_TYPE_INT64);
  signals[STATUS] = g_signal_new ("status", type, G_SIGNAL_RUN_LAST, 0, NULL, NULL, NULL, G_TYPE_NONE, 1, G_TYPE_STRING);
  signals[DETAILS] = g_signal_new ("details", type, G_SIGNAL_RUN_LAST, 0, NULL, NULL, NULL, G_TYPE_NONE, 1, G_TYPE_STRING);
  signals[STEP_PROGRESS] = g_signal_new ("step-progress", type, G_SIGNAL_RUN_LAST, 0, NULL, NULL, NULL, G_TYPE_NONE, 1, G_TYPE_POINTER);
}

static void
mesh_task_init (MeshTask *task)
{
  MeshTaskPrivate *data = mesh_task_get_instance_private (task);
  data->id = g_uuid_string_random ();
  data->steps = g_ptr_array_new_with_free_func (free_progress);
  data->warnings = g_ptr_array_new_with_free_func (g_free);
  data->total = 100;
}

gboolean
mesh_task_start (MeshTask *task)
{
  MeshTaskPrivate *data = mesh_task_get_instance_private (task);
  if (data->state == MESH_TASK_RUNNING || data->completing || !MESH_TASK_GET_CLASS (task)->execute)
    return FALSE;
  g_autoptr (MeshTask) guard = g_object_ref (task);
  g_clear_error (&data->error);
  g_ptr_array_set_size (data->steps, 0);
  data->has_steps = FALSE;
  g_ptr_array_set_size (data->warnings, 0);
  g_clear_object (&data->cancellable);
  data->cancellable = g_cancellable_new ();
  data->state = MESH_TASK_RUNNING;
  g_object_ref (task);
  g_signal_emit (task, signals[STARTED], 0);
  if (data->state == MESH_TASK_RUNNING)
    MESH_TASK_GET_CLASS (task)->execute (task);
  return TRUE;
}

static void
finish (MeshTask *task, MeshTaskState state, const GError *error)
{
  MeshTaskPrivate *data = mesh_task_get_instance_private (task);
  if (data->state != MESH_TASK_RUNNING)
    return;
  data->state = state;
  data->completing = TRUE;
  data->error = error ? g_error_copy (error) : NULL;
  if (error)
    g_signal_emit (task, signals[FAILED], 0, data->error);
  else
    g_signal_emit (task, signals[SUCCEEDED], 0);
  g_signal_emit (task, signals[FINISHED], 0);
  data->completing = FALSE;
  g_object_unref (task);
}

gboolean
mesh_task_can_abort (MeshTask *task)
{
  MeshTaskClass *klass = MESH_TASK_GET_CLASS (task);
  return mesh_task_state (task) == MESH_TASK_RUNNING && klass->abort &&
         (!klass->can_abort || klass->can_abort (task));
}

gboolean
mesh_task_abort (MeshTask *task)
{
  return mesh_task_can_abort (task) && MESH_TASK_GET_CLASS (task)->abort (task);
}

MeshTaskState
mesh_task_state (MeshTask *task)
{
  MeshTaskPrivate *data = mesh_task_get_instance_private (task);
  return data->state;
}
const GError *
mesh_task_error (MeshTask *task)
{
  MeshTaskPrivate *data = mesh_task_get_instance_private (task);
  return data->error;
}
GCancellable *
mesh_task_cancellable (MeshTask *task)
{
  MeshTaskPrivate *data = mesh_task_get_instance_private (task);
  return data->cancellable;
}
const gchar *
mesh_task_id (MeshTask *task)
{
  MeshTaskPrivate *data = mesh_task_get_instance_private (task);
  return data->id;
}
const gchar *
mesh_task_status (MeshTask *task)
{
  MeshTaskPrivate *data = mesh_task_get_instance_private (task);
  return data->status ? data->status : "";
}
const gchar *
mesh_task_details (MeshTask *task)
{
  MeshTaskPrivate *data = mesh_task_get_instance_private (task);
  return data->details ? data->details : "";
}
void
mesh_task_progress (MeshTask *task, gint64 *current, gint64 *total)
{
  MeshTaskPrivate *data = mesh_task_get_instance_private (task);
  if (current)
    *current = data->current;
  if (total)
    *total = data->total;
}
void
mesh_task_set_status (MeshTask *task, const gchar *status)
{
  MeshTaskPrivate *data = mesh_task_get_instance_private (task);
  if (mesh_strings_set (&data->status, status))
    g_signal_emit (task, signals[STATUS], 0, data->status);
}
void
mesh_task_set_details (MeshTask *task, const gchar *details)
{
  MeshTaskPrivate *data = mesh_task_get_instance_private (task);
  if (mesh_strings_set (&data->details, details))
    g_signal_emit (task, signals[DETAILS], 0, data->details);
}
void
mesh_task_set_progress (MeshTask *task, gint64 current, gint64 total)
{
  MeshTaskPrivate *data = mesh_task_get_instance_private (task);
  data->current = current;
  data->total = total;
  g_signal_emit (task, signals[PROGRESS], 0, current, total);
}
static void
publish_step (MeshTask *task, const MeshTaskStepProgress *step, gboolean keep_finished)
{
  MeshTaskPrivate *data = mesh_task_get_instance_private (task);
  guint i = 0;
  for (; i < data->steps->len; ++i)
    if (g_str_equal (((MeshTaskStepProgress *) data->steps->pdata[i])->id, step->id))
      break;
  if (step->state == MESH_TASK_RUNNING || keep_finished)
    {
      if (i == data->steps->len)
        {
          MeshTaskStepProgress *snapshot = g_new0 (MeshTaskStepProgress, 1);
          snapshot->id = g_strdup (step->id);
          g_ptr_array_add (data->steps, snapshot);
        }
      MeshTaskStepProgress *snapshot = data->steps->pdata[i];
      snapshot->state = step->state;
      snapshot->current = step->current;
      snapshot->total = step->total;
      mesh_strings_set (&snapshot->status, step->status);
      mesh_strings_set (&snapshot->details, step->details);
    }
  else if (i < data->steps->len)
    g_ptr_array_remove_index (data->steps, i);
  data->has_steps |= step->state == MESH_TASK_RUNNING;
  g_signal_emit (task, signals[STEP_PROGRESS], 0, step);
}

void
mesh_task_report_step (MeshTask *task, MeshTask *child)
{
  if (task == child)
    return;
  MeshTaskStepProgress step = {
    .id = (gchar *) mesh_task_id (child),
    .status = (gchar *) mesh_task_status (child),
    .details = (gchar *) mesh_task_details (child),
    .state = mesh_task_state (child),
  };
  mesh_task_progress (child, &step.current, &step.total);
  publish_step (task, &step, TRUE);
}

void
mesh_task_update_step (MeshTask *task, const MeshTaskStepProgress *step)
{
  publish_step (task, step, FALSE);
}

gboolean
mesh_task_has_steps (MeshTask *task)
{
  MeshTaskPrivate *data = mesh_task_get_instance_private (task);
  return data->has_steps;
}
GPtrArray *
mesh_task_steps (MeshTask *task)
{
  MeshTaskPrivate *data = mesh_task_get_instance_private (task);
  GPtrArray *steps = g_ptr_array_new_with_free_func (free_progress);
  for (guint i = 0; i < data->steps->len; ++i)
    {
      const MeshTaskStepProgress *step = data->steps->pdata[i];
      MeshTaskStepProgress *copy = g_new (MeshTaskStepProgress, 1);
      *copy = *step;
      copy->id = g_strdup (step->id);
      copy->status = g_strdup (step->status);
      copy->details = g_strdup (step->details);
      g_ptr_array_add (steps, copy);
    }
  return steps;
}
void
mesh_task_add_warning (MeshTask *task, const gchar *message)
{
  MeshTaskPrivate *data = mesh_task_get_instance_private (task);
  g_ptr_array_add (data->warnings, g_strdup (message));
}
gchar **
mesh_task_warnings (MeshTask *task)
{
  MeshTaskPrivate *data = mesh_task_get_instance_private (task);
  gchar **messages = g_new0 (gchar *, data->warnings->len + 1);
  for (guint i = 0; i < data->warnings->len; ++i)
    messages[i] = g_strdup (data->warnings->pdata[i]);
  return messages;
}
void
mesh_task_succeed (MeshTask *task)
{
  finish (task, MESH_TASK_SUCCEEDED, NULL);
}
void
mesh_task_fail (MeshTask *task, const GError *error)
{
  if (g_error_matches (error, G_IO_ERROR, G_IO_ERROR_CANCELLED))
    finish (task, MESH_TASK_ABORTED, error);
  else if (error)
    finish (task, MESH_TASK_FAILED, error);
  else
    mesh_task_fail_message (task, "Task failed");
}
void
mesh_task_fail_message (MeshTask *task, const gchar *message)
{
  g_autoptr (GError) error = g_error_new_literal (G_IO_ERROR, G_IO_ERROR_FAILED, message);
  mesh_task_fail (task, error);
}
void
mesh_task_aborted (MeshTask *task)
{
  g_autoptr (GError) error = g_error_new_literal (G_IO_ERROR, G_IO_ERROR_CANCELLED, "Task aborted");
  mesh_task_fail (task, error);
}
