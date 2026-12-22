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

#include "mesh-launch-task.h"

#include <errno.h>
#include <string.h>

#include "mesh-file-system.h"

#include "mesh-i18n.h"

struct _MeshLaunchTask
{
  MeshTask parent;
  MeshInstance *instance;
  MeshLogModel *log;
  GPtrArray *steps;
  GHashTable *censor;
  MeshLaunchStep *active;
  gchar *native_directory;
  MeshJavaCheckResult *java;
  guint started;
  gint64 pid;
  gboolean waiting;
  gboolean owns_instance;
};

enum
{
  READY,
  REQUEST_PROGRESS,
  REQUEST_LOGGING,
  N_SIGNALS
};
static guint signals[N_SIGNALS];

G_DEFINE_TYPE (MeshLaunchTask, mesh_launch_task, MESH_TYPE_TASK)

static void next (MeshLaunchTask *launch);

static void
clear_native_directory (MeshLaunchTask *launch)
{
  if (launch->native_directory)
    {
      mesh_fs_remove (launch->native_directory, NULL);
      g_clear_pointer (&launch->native_directory, g_free);
    }
}

static void
complete (MeshLaunchTask *launch, MeshTaskState state, const GError *error)
{
  launch->active = NULL;
  launch->waiting = FALSE;
  while (launch->started)
    mesh_launch_step_cleanup (launch->steps->pdata[--launch->started]);
  clear_native_directory (launch);
  if (launch->owns_instance)
    {
      launch->owns_instance = FALSE;
      mesh_instance_set_crashed (launch->instance, state == MESH_TASK_FAILED);
      mesh_instance_set_running (launch->instance, FALSE);
      if (mesh_instance_launch_task (launch->instance) == launch)
        mesh_instance_set_launch_task (launch->instance, NULL);
    }
  if (state == MESH_TASK_SUCCEEDED)
    mesh_task_succeed (MESH_TASK (launch));
  else
    mesh_task_fail (MESH_TASK (launch), error);
}

static void
step_finished (MeshTask *step, MeshLaunchTask *launch)
{
  g_signal_handlers_disconnect_by_data (step, launch);
  mesh_task_report_step (MESH_TASK (launch), step);
  if (mesh_task_state (step) == MESH_TASK_SUCCEEDED)
    next (launch);
  else
    {
      const GError *error = mesh_task_error (step);
      if (mesh_task_state (step) == MESH_TASK_FAILED && error)
        mesh_launch_task_log (launch, MESH_LOG_ERROR, error->message);
      complete (launch, mesh_task_state (step), error);
    }
}

static void
progress (MeshTask *step, gint64 current, gint64 total, MeshLaunchTask *launch)
{
  mesh_task_set_progress (MESH_TASK (launch), current, total);
  mesh_task_report_step (MESH_TASK (launch), step);
}

static void
next (MeshLaunchTask *launch)
{
  launch->waiting = FALSE;
  if (launch->started == launch->steps->len)
    {
      complete (launch, MESH_TASK_SUCCEEDED, NULL);
      return;
    }
  MeshLaunchStep *step = launch->steps->pdata[launch->started++];
  launch->active = step;
  g_signal_connect_object (step, "started", G_CALLBACK (mesh_task_report_step), launch, G_CONNECT_SWAPPED);
  g_signal_connect_object (step, "finished", G_CALLBACK (step_finished), launch, G_CONNECT_DEFAULT);
  g_signal_connect_object (step, "progress", G_CALLBACK (progress), launch, G_CONNECT_DEFAULT);
  g_signal_connect_object (step, "status", G_CALLBACK (mesh_task_set_status), launch, G_CONNECT_SWAPPED);
  g_signal_connect_object (step, "details", G_CALLBACK (mesh_task_set_details), launch, G_CONNECT_SWAPPED);
  g_signal_connect_object (step, "step-progress", G_CALLBACK (mesh_task_update_step), launch, G_CONNECT_SWAPPED);
  if (!mesh_task_start (MESH_TASK (step)))
    {
      g_signal_handlers_disconnect_by_data (step, launch);
      --launch->started;
      g_autoptr (GError) error = g_error_new_literal (G_IO_ERROR, G_IO_ERROR_BUSY, "Could not start launch step");
      complete (launch, MESH_TASK_FAILED, error);
    }
}

static void
execute (MeshTask *task)
{
  MeshLaunchTask *launch = MESH_LAUNCH_TASK (task);
  if (mesh_instance_is_running (launch->instance))
    {
      mesh_task_fail_message (task, "The instance is already running");
      return;
    }
  g_clear_pointer (&launch->java, mesh_java_check_result_free);
  launch->pid = -1;
  launch->owns_instance = TRUE;
  mesh_instance_set_crashed (launch->instance, FALSE);
  mesh_instance_set_running (launch->instance, TRUE);
  mesh_instance_set_launch_task (launch->instance, launch);
  next (launch);
}

static gboolean
can_abort (MeshTask *task)
{
  MeshLaunchStep *step = MESH_LAUNCH_TASK (task)->active;
  return step && mesh_task_can_abort (MESH_TASK (step));
}

static gboolean
abort_launch (MeshTask *task)
{
  return mesh_task_abort (MESH_TASK (MESH_LAUNCH_TASK (task)->active));
}

static void
mesh_launch_task_finalize (GObject *object)
{
  MeshLaunchTask *launch = MESH_LAUNCH_TASK (object);
  clear_native_directory (launch);
  g_clear_pointer (&launch->java, mesh_java_check_result_free);
  g_clear_object (&launch->instance);
  g_clear_object (&launch->log);
  g_clear_pointer (&launch->censor, g_hash_table_unref);
  g_ptr_array_unref (launch->steps);
  G_OBJECT_CLASS (mesh_launch_task_parent_class)->finalize (object);
}

static void
mesh_launch_task_class_init (MeshLaunchTaskClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = mesh_launch_task_finalize;
  MeshTaskClass *task = MESH_TASK_CLASS (klass);
  task->execute = execute;
  task->can_abort = can_abort;
  task->abort = abort_launch;
  const GType type = G_TYPE_FROM_CLASS (klass);
  signals[READY] = g_signal_new ("ready-for-launch", type, G_SIGNAL_RUN_LAST, 0, NULL, NULL, NULL, G_TYPE_NONE, 0);
  signals[REQUEST_PROGRESS] = g_signal_new ("request-progress", type, G_SIGNAL_RUN_LAST,
                                            0, NULL, NULL, NULL, G_TYPE_NONE, 1, MESH_TYPE_TASK);
  signals[REQUEST_LOGGING] = g_signal_new ("request-logging", type, G_SIGNAL_RUN_LAST, 0, NULL, NULL, NULL, G_TYPE_NONE, 0);
}

static void
mesh_launch_task_init (MeshLaunchTask *launch)
{
  launch->steps = g_ptr_array_new_with_free_func (g_object_unref);
  launch->pid = -1;
}

MeshLaunchTask *
mesh_launch_task_new (MeshInstance *instance)
{
  MeshLaunchTask *launch = g_object_new (MESH_TYPE_LAUNCH_TASK, NULL);
  launch->instance = g_object_ref (instance);
  return launch;
}

static gboolean
add_step (MeshLaunchTask *launch, MeshLaunchStep *step, gint position)
{
  if (mesh_task_state (MESH_TASK (launch)) == MESH_TASK_RUNNING || !mesh_launch_step_bind (step, launch))
    return FALSE;
  g_ptr_array_insert (launch->steps, position, g_object_ref (step));
  return TRUE;
}
gboolean
mesh_launch_task_append (MeshLaunchTask *task, MeshLaunchStep *step)
{
  return add_step (task, step, -1);
}
gboolean
mesh_launch_task_prepend (MeshLaunchTask *task, MeshLaunchStep *step)
{
  return add_step (task, step, 0);
}
const MeshJavaCheckResult *
mesh_launch_task_java (MeshLaunchTask *task)
{
  return task ? task->java : NULL;
}

void
mesh_launch_task_set_java (MeshLaunchTask *task, MeshJavaCheckResult *java)
{
  g_clear_pointer (&task->java, mesh_java_check_result_free);
  task->java = java;
}

MeshInstance *
mesh_launch_task_instance (MeshLaunchTask *task)
{
  return task->instance;
}
const gchar *
mesh_launch_task_create_native_directory (MeshLaunchTask *task, const gchar *path, GError **error)
{
  if (task->native_directory)
    return task->native_directory;

  g_autofree gchar *directory = g_strconcat (path, "-XXXXXX", NULL);
  if (!g_mkdtemp (directory))
    {
      gint code = errno;
      g_set_error (error, G_IO_ERROR, g_io_error_from_errno (code), "%s: %s", path, g_strerror (code));
      return NULL;
    }
  task->native_directory = g_steal_pointer (&directory);
  return task->native_directory;
}

const gchar *
mesh_launch_task_native_directory (MeshLaunchTask *task)
{
  return task->native_directory;
}

void
mesh_launch_task_set_pid (MeshLaunchTask *task, gint64 pid)
{
  task->pid = pid;
}
gint64
mesh_launch_task_pid (MeshLaunchTask *task)
{
  return task->pid;
}
gboolean
mesh_launch_task_has_profiler (MeshLaunchTask *task)
{
  return g_object_get_data (G_OBJECT (task), MESH_LAUNCH_TASK_PROFILER_DATA) != NULL;
}
gboolean
mesh_launch_task_waiting (MeshLaunchTask *task)
{
  return task->waiting;
}

void
mesh_launch_task_request_logging (MeshLaunchTask *task)
{
  g_signal_emit (task, signals[REQUEST_LOGGING], 0);
}

void
mesh_launch_task_wait (MeshLaunchTask *task, MeshLaunchStep *step, MeshTask *child)
{
  if (step != task->active || task->waiting)
    return;
  task->waiting = TRUE;
  const guint signal = child ? signals[REQUEST_PROGRESS] : signals[READY];
  if (!g_signal_has_handler_pending (task, signal, 0, FALSE))
    mesh_launch_task_proceed (task);
  else if (child)
    g_signal_emit (task, signal, 0, child);
  else
    g_signal_emit (task, signal, 0);
}

void
mesh_launch_task_proceed (MeshLaunchTask *task)
{
  if (task->waiting && task->active)
    {
      task->waiting = FALSE;
      mesh_launch_step_proceed (task->active);
    }
}

MeshLogModel *
mesh_launch_task_log_model (MeshLaunchTask *task)
{
  if (!task->log)
    {
      task->log = mesh_log_model_new ();
      const guint configured_limit = mesh_instance_console_limit (task->instance);
      const guint limit = configured_limit ? configured_limit : 100000;
      g_autofree gchar *lines = g_strdup_printf ("%u", limit);
      g_autofree gchar *overflow = mesh_format (C_ ("LaunchTask|", "MeshMC stopped watching the game log because the log length surpassed %1 lines.\n"
                                                                   "You may have to fix your mods because the game is still logging to files and"
                                                                   " likely wasting harddrive space at an alarming rate!"),
                                                (const gchar *const[]){ lines, NULL });
      mesh_log_model_set_limit (task->log, limit, mesh_instance_stops_on_console_overflow (task->instance), overflow);
    }
  return task->log;
}

void
mesh_launch_task_set_censor (MeshLaunchTask *task, GHashTable *filter)
{
  g_clear_pointer (&task->censor, g_hash_table_unref);
  if (filter)
    {
      task->censor = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, g_free);
      GHashTableIter iter;
      gpointer key, value;
      g_hash_table_iter_init (&iter, filter);
      while (g_hash_table_iter_next (&iter, &key, &value))
        if (*(gchar *) key)
          g_hash_table_insert (task->censor, g_strdup (key), g_strdup (value));
    }
}

gchar *
mesh_launch_task_censor (MeshLaunchTask *task, const gchar *text)
{
  if (!task->censor || !g_hash_table_size (task->censor))
    return g_strdup (text);
  g_autoptr (GString) out = g_string_new (NULL);
  for (const gchar *p = text; *p;)
    {
      GHashTableIter iter;
      gpointer key, value;
      const gchar *replacement = NULL;
      gsize longest = 0;
      g_hash_table_iter_init (&iter, task->censor);
      while (g_hash_table_iter_next (&iter, &key, &value))
        {
          const gsize length = strlen (key);
          if (length > longest && g_str_has_prefix (p, key))
            {
              replacement = value;
              longest = length;
            }
        }
      if (longest)
        {
          if (replacement)
            g_string_append (out, replacement);
          p += longest;
        }
      else
        g_string_append_c (out, *p++);
    }
  return g_string_free_and_steal (g_steal_pointer (&out));
}

void
mesh_launch_task_log (MeshLaunchTask *task, MeshLogLevel level, const gchar *text)
{
  gsize prefix = 0;
  const MeshLogLevel marker = mesh_log_level_from_line (text, strlen (text), &prefix);
  if (marker != MESH_LOG_UNKNOWN)
    level = marker;
  text += prefix;
  if (level == MESH_LOG_STDERR || level == MESH_LOG_STDOUT || level == MESH_LOG_UNKNOWN)
    level = mesh_instance_guess_level (task->instance, text, level);
  g_autofree gchar *censored = mesh_launch_task_censor (task, text);
  mesh_log_model_append (mesh_launch_task_log_model (task), level, censored);
}

gchar *
mesh_launch_task_substitute (MeshLaunchTask *task, const gchar *command)
{
  g_autoptr (GHashTable) variables = mesh_instance_variables (task->instance);
  g_autoptr (GString) text = g_string_new (NULL);
  for (const gchar *p = command; *p;)
    {
      if (*p == '$' && (g_ascii_isalpha (p[1]) || p[1] == '_'))
        {
          const gchar *start = ++p;
          while (g_ascii_isalnum (*p) || *p == '_')
            ++p;
          g_autofree gchar *key = g_strndup (start, p - start);
          const gchar *value = g_hash_table_lookup (variables, key);
          if (!value)
            value = g_getenv (key);
          if (value)
            g_string_append (text, value);
          else
            g_string_append_len (text, start - 1, p - start + 1);
        }
      else
        g_string_append_c (text, *p++);
    }
  return g_string_free_and_steal (g_steal_pointer (&text));
}
