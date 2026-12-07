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

#include "mesh-net-job.h"
#include "mesh-i18n.h"

G_DEFINE_ABSTRACT_TYPE (MeshNetAction, mesh_net_action, G_TYPE_OBJECT)

static void
mesh_net_action_class_init (MeshNetActionClass *klass)
{
  (void) klass;
}

static void
mesh_net_action_init (MeshNetAction *action)
{
  (void) action;
}

const gchar *
mesh_net_action_name (MeshNetAction *action)
{
  MeshNetActionClass *klass = MESH_NET_ACTION_GET_CLASS (action);
  return klass->name ? klass->name (action) : NULL;
}

void
mesh_net_action_run_async (MeshNetAction *action, GCancellable *cancellable, MeshNetProgress progress, gpointer progress_data, GAsyncReadyCallback callback, gpointer data)
{
  MESH_NET_ACTION_GET_CLASS (action)->run_async (action, cancellable, progress, progress_data, callback, data);
}

MeshNetResponse *
mesh_net_action_run_finish (MeshNetAction *action, GAsyncResult *result, GError **error)
{
  return MESH_NET_ACTION_GET_CLASS (action)->run_finish (action, result, error);
}

void
mesh_net_response_free (MeshNetResponse *response)
{
  if (!response)
    return;
  g_clear_pointer (&response->body, g_bytes_unref);
  g_free (response->uri);
  g_free (response);
}

enum
{
  MAX_ACTIVE = 6,
  MAX_ATTEMPTS = 4
};

typedef struct
{
  MeshNetAction *action;
  guint index;
  guint attempt;
  GTask *inflight;
  gchar *step_id;
  gchar *step_name;
  GError *failure;
} JobPart;

typedef struct
{
  gchar *name;
  MeshTask *owner;
  GPtrArray *parts;
  GPtrArray *successes;
  GPtrArray *failures;
  GQueue queue;
  guint active;
  MeshNetJobProgress progress;
  gpointer progress_data;
} NetJob;

static void
part_free (gpointer data)
{
  JobPart *part = data;
  g_object_unref (part->action);
  g_free (part->step_id);
  g_free (part->step_name);
  g_clear_error (&part->failure);
  g_free (part);
}

static void
job_free (gpointer data)
{
  NetJob *job = data;
  g_queue_clear (&job->queue);
  g_ptr_array_unref (job->parts);
  g_clear_pointer (&job->successes, g_ptr_array_unref);
  g_ptr_array_unref (job->failures);
  g_free (job->name);
  g_clear_object (&job->owner);
  g_free (job);
}

gchar *
mesh_net_transfer_details (guint64 received, gint64 total)
{
  if (total <= 0 && received == 0)
    return NULL;
  g_autofree gchar *done = g_strdup_printf ("%" G_GUINT64_FORMAT " bytes", received);
  if (total <= 0)
    return g_steal_pointer (&done);
  g_autofree gchar *size = g_strdup_printf ("%" G_GINT64_FORMAT " bytes", total);
  return mesh_format (C_ ("NetJob|", "%1 of %2"), (const gchar *const[]){ done, size, NULL });
}

gchar *
mesh_net_file_count_details (guint completed, guint total)
{
  g_autofree gchar *done = g_strdup_printf ("%u", completed);
  g_autofree gchar *count = g_strdup_printf ("%u", total);
  return mesh_format (C_ ("NetJob|", "%1 out of %2 files done"), (const gchar *const[]){ done, count, NULL });
}

static void
publish_step (NetJob *job, JobPart *part, MeshNetPartState state, guint64 received, gint64 total)
{
  if (!part->step_id && state == MESH_NET_PART_RUNNING)
    {
      part->step_id = g_uuid_string_random ();
      const gchar *name = mesh_net_action_name (part->action);
      g_autoptr (GUri) uri = name ? g_uri_parse (name, G_URI_FLAGS_PARSE_RELAXED, NULL) : NULL;
      if (job->parts->len == 1 && *job->name)
        part->step_name = g_strdup (job->name);
      else if (uri && *g_uri_get_path (uri) && !g_str_has_suffix (g_uri_get_path (uri), "/"))
        part->step_name = g_path_get_basename (g_uri_get_path (uri));
      else
        part->step_name = g_strdup (name ? name : job->name);
    }
  if (!part->step_id)
    return;
  g_autofree gchar *details = state == MESH_NET_PART_RUNNING ? mesh_net_transfer_details (received, total) : NULL;
  const MeshTaskState states[] = {
    [MESH_NET_PART_WAITING] = MESH_TASK_IDLE,
    [MESH_NET_PART_RUNNING] = MESH_TASK_RUNNING,
    [MESH_NET_PART_SUCCEEDED] = MESH_TASK_SUCCEEDED,
    [MESH_NET_PART_FAILED] = MESH_TASK_FAILED,
  };
  MeshTaskStepProgress step = {
    .id = part->step_id,
    .status = part->step_name,
    .details = details,
    .state = states[state],
    .current = (gint64) MIN (received, (guint64) G_MAXINT64),
    .total = total,
  };
  mesh_task_update_step (job->owner, &step);
  if (state != MESH_NET_PART_RUNNING)
    {
      g_clear_pointer (&part->step_id, g_free);
      g_clear_pointer (&part->step_name, g_free);
    }
}

static void
publish (NetJob *job, JobPart *part, MeshNetPartState state, guint64 received, gint64 total)
{
  if (job->owner)
    publish_step (job, part, state, received, total);
  if (job->progress)
    job->progress (part->index, state, part->attempt, received, total, job->progress_data);
}

static void
part_progress (guint64 received, gint64 total, gpointer data)
{
  JobPart *part = data;
  publish (g_task_get_task_data (part->inflight), part, MESH_NET_PART_RUNNING, received, total);
}

static void start_more (GTask *task);

static void
part_done (GObject *source, GAsyncResult *result, gpointer data)
{
  JobPart *part = data;
  g_autoptr (GTask) task = g_steal_pointer (&part->inflight);
  NetJob *job = g_task_get_task_data (task);
  g_autoptr (GError) error = NULL;
  MeshNetResponse *response = mesh_net_action_run_finish (MESH_NET_ACTION (source), result, &error);
  --job->active;
  if (response)
    {
      job->successes->pdata[part->index] = response;
      publish (job, part, MESH_NET_PART_SUCCEEDED, 1, 1);
    }
  else if (!g_task_get_cancellable (task) || !g_cancellable_is_cancelled (g_task_get_cancellable (task)))
    {
      if (!g_error_matches (error, G_IO_ERROR, G_IO_ERROR_CANCELLED) && part->attempt < MAX_ATTEMPTS)
        {
          g_queue_push_tail (&job->queue, part);
          publish (job, part, MESH_NET_PART_WAITING, 0, -1);
        }
      else
        {
          part->failure = g_steal_pointer (&error);
          g_ptr_array_add (job->failures, part);
          publish (job, part, MESH_NET_PART_FAILED, 0, -1);
        }
    }
  else
    publish (job, part, MESH_NET_PART_FAILED, 0, -1);

  start_more (task);
}

static void
start_more (GTask *task)
{
  NetJob *job = g_task_get_task_data (task);
  GCancellable *cancellable = g_task_get_cancellable (task);
  while (job->active < MAX_ACTIVE && !g_queue_is_empty (&job->queue) &&
         (!cancellable || !g_cancellable_is_cancelled (cancellable)))
    {
      JobPart *part = g_queue_pop_head (&job->queue);
      ++job->active;
      ++part->attempt;
      part->inflight = g_object_ref (task);
      publish (job, part, MESH_NET_PART_RUNNING, 0, -1);
      mesh_net_action_run_async (part->action, cancellable, part_progress, part, part_done, part);
    }
  if (job->active)
    return;
  if (g_task_return_error_if_cancelled (task))
    return;
  if (job->failures->len)
    {
      g_autoptr (GString) description = g_string_new (NULL);
      for (guint i = 0; i < job->failures->len; ++i)
        {
          const JobPart *part = job->failures->pdata[i];
          g_string_append_printf (description, "\n%s", mesh_net_action_name (part->action));
          if (part->failure)
            g_string_append_printf (description, ": %s", part->failure->message);
        }
      g_task_return_new_error (task, G_IO_ERROR, G_IO_ERROR_FAILED, "Job '%s' failed to process:%s",
                               job->name, description->str);
    }
  else
    g_task_return_pointer (task, g_steal_pointer (&job->successes), (GDestroyNotify) g_ptr_array_unref);
}

static gboolean
begin_job (gpointer data)
{
  start_more (data);
  return G_SOURCE_REMOVE;
}

void
mesh_net_job_run_with_steps_async (MeshTask *owner, const gchar *name, GPtrArray *actions, GCancellable *cancellable, MeshNetJobProgress progress, gpointer progress_data, GAsyncReadyCallback callback, gpointer data)
{
  g_autoptr (GTask) task = g_task_new (NULL, cancellable, callback, data);
  g_task_set_source_tag (task, mesh_net_job_run_async);
  g_task_set_check_cancellable (task, FALSE);
  NetJob *job = g_new0 (NetJob, 1);
  job->name = g_strdup (name);
  job->owner = owner ? g_object_ref (owner) : NULL;
  job->parts = g_ptr_array_new_with_free_func (part_free);
  job->successes = g_ptr_array_new_with_free_func ((GDestroyNotify) mesh_net_response_free);
  job->failures = g_ptr_array_new ();
  job->progress = progress;
  job->progress_data = progress_data;
  g_ptr_array_set_size (job->successes, actions->len);
  for (guint i = 0; i < actions->len; ++i)
    {
      JobPart *part = g_new0 (JobPart, 1);
      part->action = g_object_ref (actions->pdata[i]);
      part->index = i;
      g_ptr_array_add (job->parts, part);
      g_queue_push_tail (&job->queue, part);
    }
  g_task_set_task_data (task, job, job_free);
  g_autoptr (GSource) source = g_idle_source_new ();
  g_source_set_callback (source, begin_job, g_object_ref (task), g_object_unref);
  g_source_attach (source, g_task_get_context (task));
}

void
mesh_net_job_run_async (const gchar *name, GPtrArray *actions, GCancellable *cancellable, MeshNetJobProgress progress, gpointer progress_data, GAsyncReadyCallback callback, gpointer data)
{
  mesh_net_job_run_with_steps_async (NULL, name, actions, cancellable, progress, progress_data, callback, data);
}

GPtrArray *
mesh_net_job_run_finish (GAsyncResult *result, GStrv *failed, GError **error)
{
  GTask *task = G_TASK (result);
  if (failed)
    {
      const NetJob *job = g_task_get_task_data (task);
      *failed = g_new0 (gchar *, job->failures->len + 1);
      for (guint i = 0; i < job->failures->len; ++i)
        {
          const JobPart *part = job->failures->pdata[i];
          (*failed)[i] = g_strdup (mesh_net_action_name (part->action));
        }
    }
  return g_task_propagate_pointer (task, error);
}
