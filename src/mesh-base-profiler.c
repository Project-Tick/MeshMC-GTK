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

#include "mesh-base-profiler.h"

#include "mesh-i18n.h"
#include "mesh-logged-process.h"

struct _MeshProfiler
{
  GObject parent_instance;
  MeshSettings *settings;
  MeshProfilerPrepare prepare;
  MeshLoggedProcess *process;
  gboolean attached;
  gboolean started;
};

G_DEFINE_FINAL_TYPE (MeshProfiler, mesh_profiler, G_TYPE_OBJECT)

enum
{
  READY_TO_LAUNCH,
  ABORT_LAUNCH,
  SIGNAL_COUNT
};
static guint signals[SIGNAL_COUNT];

static void
stop (MeshProfiler *profiler)
{
  if (profiler->process)
    {
      g_signal_handlers_disconnect_by_data (profiler->process, profiler);
      g_clear_object (&profiler->process);
    }
}

static void
mesh_profiler_dispose (GObject *object)
{
  MeshProfiler *profiler = MESH_PROFILER (object);
  stop (profiler);
  g_clear_object (&profiler->settings);
  G_OBJECT_CLASS (mesh_profiler_parent_class)->dispose (object);
}

static void
mesh_profiler_class_init (MeshProfilerClass *klass)
{
  G_OBJECT_CLASS (klass)->dispose = mesh_profiler_dispose;
  const GType type = G_TYPE_FROM_CLASS (klass);
  signals[READY_TO_LAUNCH] = g_signal_new ("ready-to-launch", type, G_SIGNAL_RUN_LAST,
                                           0, NULL, NULL, NULL, G_TYPE_NONE, 1, G_TYPE_STRING);
  signals[ABORT_LAUNCH] = g_signal_new ("abort-launch", type, G_SIGNAL_RUN_LAST,
                                        0, NULL, NULL, NULL, G_TYPE_NONE, 1, G_TYPE_STRING);
}

static void
mesh_profiler_init (MeshProfiler *profiler)
{
  (void) profiler;
}

MeshProfiler *
mesh_profiler_new (MeshSettings *settings, MeshProfilerPrepare prepare)
{
  MeshProfiler *profiler = g_object_new (MESH_TYPE_PROFILER, NULL);
  profiler->settings = g_object_ref (settings);
  profiler->prepare = prepare;
  return profiler;
}

static void
state_changed (MeshLoggedProcess *process, gint state, MeshProfiler *profiler)
{
  if (state == MESH_PROCESS_FINISHED || state == MESH_PROCESS_CRASHED)
    {
      const gboolean failed = state == MESH_PROCESS_CRASHED || mesh_logged_process_exit_code (process) != 0;
      stop (profiler);
      if (failed)
        g_signal_emit (profiler, signals[ABORT_LAUNCH], 0, C_ ("BaseProfiler|", "Profiler aborted"));
    }
}

static void
launch_ready (MeshLaunchTask *launch, MeshProfiler *profiler)
{
  if (profiler->started)
    return;
  profiler->started = TRUE;
  const gint64 pid = mesh_launch_task_pid (launch);
  if (pid <= 0)
    {
      g_signal_emit (profiler, signals[ABORT_LAUNCH], 0, _ ("The game process is not running"));
      return;
    }

  g_autofree gchar *message = NULL;
  g_autoptr (GError) error = NULL;
  g_auto (GStrv) argv = profiler->prepare (profiler->settings, pid, &message, &error);
  if (argv)
    {
      profiler->process = mesh_logged_process_new ();
      g_signal_connect_object (profiler->process, "state-changed", G_CALLBACK (state_changed), profiler, G_CONNECT_DEFAULT);
      if (mesh_logged_process_start (profiler->process, (const gchar *const *) argv, NULL, NULL, &error))
        {
          if (g_signal_has_handler_pending (profiler, signals[READY_TO_LAUNCH], 0, FALSE))
            g_signal_emit (profiler, signals[READY_TO_LAUNCH], 0, message);
          else
            mesh_launch_task_proceed (launch);
          return;
        }
      stop (profiler);
    }
  g_signal_emit (profiler, signals[ABORT_LAUNCH], 0, error ? error->message : _ ("The process failed to start."));
}

static void
launch_aborted (MeshProfiler *profiler, const gchar *message, MeshLaunchTask *launch)
{
  (void) profiler;
  if (mesh_task_state (MESH_TASK (launch)) == MESH_TASK_RUNNING)
    {
      mesh_launch_task_log (launch, MESH_LOG_ERROR, message);
      mesh_task_abort (MESH_TASK (launch));
    }
}

static void
launch_finished (MeshTask *task, MeshProfiler *profiler)
{
  (void) task;
  stop (profiler);
}

gboolean
mesh_profiler_attach (MeshProfiler *profiler, MeshLaunchTask *launch, GError **error)
{
  if (profiler->attached || g_object_get_data (G_OBJECT (launch), MESH_LAUNCH_TASK_PROFILER_DATA) ||
      mesh_task_state (MESH_TASK (launch)) != MESH_TASK_IDLE)
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_PENDING, "A profiler must be attached to a new launch and used once");
      return FALSE;
    }
  profiler->attached = TRUE;
  g_object_set_data_full (G_OBJECT (launch), MESH_LAUNCH_TASK_PROFILER_DATA, g_object_ref (profiler), g_object_unref);
  g_signal_connect_object (launch, "ready-for-launch", G_CALLBACK (launch_ready), profiler, G_CONNECT_DEFAULT);
  g_signal_connect_object (launch, "finished", G_CALLBACK (launch_finished), profiler, G_CONNECT_DEFAULT);
  g_signal_connect_object (profiler, "abort-launch", G_CALLBACK (launch_aborted), launch, G_CONNECT_DEFAULT);
  return TRUE;
}

void
mesh_profiler_abort (MeshProfiler *profiler)
{
  if (!profiler->process)
    return;
  stop (profiler);
  g_signal_emit (profiler, signals[ABORT_LAUNCH], 0, C_ ("BaseProfiler|", "Profiler aborted"));
}
