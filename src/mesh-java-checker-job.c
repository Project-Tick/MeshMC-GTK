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

#include "mesh-java-checker-job.h"
#include "mesh-java-utils.h"

typedef struct
{
  gchar **paths;
  gchar *jar;
  gchar *directory;
  gchar *arguments;
  MeshJavaCheckOptions defaults;
  GPtrArray *results;
  MeshJavaProbeProgress progress;
  gpointer progress_data;
  guint next;
  guint running;
  guint finished;
} Probe;

typedef struct
{
  GTask *task;
  guint position;
} CheckRequest;

static void
probe_free (gpointer data)
{
  Probe *probe = data;
  g_strfreev (probe->paths);
  g_free (probe->jar);
  g_free (probe->directory);
  g_free (probe->arguments);
  g_clear_pointer (&probe->results, g_ptr_array_unref);
  g_free (probe);
}

static void start_checks (GTask *task);

static void
checked (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) source;
  g_autofree CheckRequest *request = data;
  g_autoptr (GTask) task = request->task;
  Probe *probe = g_task_get_task_data (task);
  g_autoptr (GError) error = NULL;
  MeshJavaCheckResult *check = mesh_java_check_finish (result, &error);
  if (!check)
    {
      check = g_new0 (MeshJavaCheckResult, 1);
      check->id = request->position;
      check->path = g_strdup (probe->paths[request->position]);
      check->stderr_log = g_strdup (error->message);
    }
  probe->results->pdata[request->position] = check;
  --probe->running;
  ++probe->finished;
  if (probe->progress)
    probe->progress (probe->finished, probe->results->len, probe->progress_data);
  start_checks (task);
}

static void
start_checks (GTask *task)
{
  Probe *probe = g_task_get_task_data (task);
  GCancellable *cancellable = g_task_get_cancellable (task);
  while (probe->running < 6 && probe->next < probe->results->len && !g_cancellable_is_cancelled (cancellable))
    {
      CheckRequest *request = g_new0 (CheckRequest, 1);
      request->task = g_object_ref (task);
      request->position = probe->next++;
      MeshJavaCheckOptions options = probe->defaults;
      options.path = probe->paths[request->position];
      options.id = request->position;
      ++probe->running;
      mesh_java_check_async (&options, cancellable, checked, request);
    }
  if (probe->running == 0 && !g_task_return_error_if_cancelled (task))
    g_task_return_pointer (task, g_steal_pointer (&probe->results), (GDestroyNotify) g_ptr_array_unref);
}

void
mesh_java_probe_async (const gchar *const *paths, const MeshJavaCheckOptions *defaults, GCancellable *cancellable, MeshJavaProbeProgress progress, gpointer progress_data, GAsyncReadyCallback callback, gpointer data)
{
  g_autoptr (GTask) task = g_task_new (NULL, cancellable, callback, data);
  g_task_set_source_tag (task, mesh_java_probe_async);
  if (!defaults)
    {
      g_task_return_new_error (task, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT, "Java checker options are missing");
      return;
    }
  g_autofree gchar *jar = defaults->checker_jar && *defaults->checker_jar ? g_strdup (defaults->checker_jar) : mesh_java_find_checker_jar (defaults->launcher_binary_directory);
  if (!jar)
    {
      g_task_return_new_error (task, G_IO_ERROR, G_IO_ERROR_NOT_FOUND, "Java checker JAR is missing");
      return;
    }
  Probe *probe = g_new0 (Probe, 1);
  probe->paths = g_strdupv ((gchar **) paths);
  probe->defaults = *defaults;
  probe->jar = g_steal_pointer (&jar);
  probe->directory = g_strdup (defaults->launcher_binary_directory);
  probe->arguments = g_strdup (defaults->args);
  probe->defaults.checker_jar = probe->jar;
  probe->defaults.launcher_binary_directory = probe->directory;
  probe->defaults.args = probe->arguments;
  probe->results = g_ptr_array_new_with_free_func ((GDestroyNotify) mesh_java_check_result_free);
  g_ptr_array_set_size (probe->results, paths ? g_strv_length (probe->paths) : 0);
  probe->progress = progress;
  probe->progress_data = progress_data;
  g_task_set_task_data (task, probe, probe_free);
  start_checks (task);
}

GPtrArray *
mesh_java_probe_finish (GAsyncResult *result, GError **error)
{
  return g_task_propagate_pointer (G_TASK (result), error);
}
