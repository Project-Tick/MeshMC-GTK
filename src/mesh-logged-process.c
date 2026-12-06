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

#include "mesh-logged-process.h"

#include "mesh-i18n.h"

typedef struct
{
  grefcount references;
  GWeakRef owner;
  GSubprocess *child;
  guint pending_streams;
  gboolean ended;
  gboolean killed;
  gint exit_code;
  MeshProcessState result;
} ProcessRun;

typedef struct
{
  ProcessRun *run;
  MeshLogLevel level;
} OutputReader;

struct _MeshLoggedProcess
{
  GObject parent_instance;
  ProcessRun *run;
  MeshProcessState state;
  gint exit_code;
  gboolean detachable;
};

G_DEFINE_TYPE (MeshLoggedProcess, mesh_logged_process, G_TYPE_OBJECT)

enum
{
  LOG,
  STATE_CHANGED,
  SIGNAL_COUNT
};

static guint signals[SIGNAL_COUNT];

static ProcessRun *
run_ref (ProcessRun *run)
{
  g_ref_count_inc (&run->references);
  return run;
}

static void
run_unref (ProcessRun *run)
{
  if (g_ref_count_dec (&run->references))
    {
      g_weak_ref_clear (&run->owner);
      g_object_unref (run->child);
      g_free (run);
    }
}

static void
mesh_logged_process_dispose (GObject *object)
{
  MeshLoggedProcess *process = MESH_LOGGED_PROCESS (object);
  if (process->run)
    {
      if (!process->detachable && !process->run->ended)
        g_subprocess_force_exit (process->run->child);
      g_weak_ref_set (&process->run->owner, NULL);
      g_clear_pointer (&process->run, run_unref);
    }
  G_OBJECT_CLASS (mesh_logged_process_parent_class)->dispose (object);
}

static void
mesh_logged_process_class_init (MeshLoggedProcessClass *klass)
{
  G_OBJECT_CLASS (klass)->dispose = mesh_logged_process_dispose;
  signals[LOG] = g_signal_new ("log", G_TYPE_FROM_CLASS (klass), G_SIGNAL_RUN_LAST,
                               0, NULL, NULL, NULL, G_TYPE_NONE, 2, G_TYPE_STRING, G_TYPE_INT);
  signals[STATE_CHANGED] = g_signal_new ("state-changed", G_TYPE_FROM_CLASS (klass), G_SIGNAL_RUN_LAST,
                                         0, NULL, NULL, NULL, G_TYPE_NONE, 1, G_TYPE_INT);
}

static void
mesh_logged_process_init (MeshLoggedProcess *process)
{
  process->state = MESH_PROCESS_IDLE;
}

MeshLoggedProcess *
mesh_logged_process_new (void)
{
  return g_object_new (MESH_TYPE_LOGGED_PROCESS, NULL);
}

static void
change_state (MeshLoggedProcess *process, MeshProcessState state)
{
  if (state != process->state)
    {
      process->state = state;
      g_signal_emit (process, signals[STATE_CHANGED], 0, state);
    }
}

static void
emit_log (MeshLoggedProcess *process, const gchar *line, MeshLogLevel level)
{
  g_signal_emit (process, signals[LOG], 0, line, level);
}

static void
finish_if_ready (ProcessRun *run)
{
  if (!run->ended || run->pending_streams)
    return;
  g_autoptr (MeshLoggedProcess) process = g_weak_ref_get (&run->owner);
  if (!process)
    return;

  process->exit_code = run->exit_code;
  if (run->result == MESH_PROCESS_ABORTED)
    emit_log (process, _ ("Process was killed by user."), MESH_LOG_ERROR);
  else
    {
      g_autofree gchar *line = NULL;
      g_autofree gchar *decimal = g_strdup_printf ("%d", run->exit_code);
      g_autofree gchar *hexadecimal = g_strdup_printf ("%x", (guint) run->exit_code);
      const gchar *arguments[] = { decimal, hexadecimal, NULL };
      if (run->result == MESH_PROCESS_FINISHED)
        line = mesh_format (C_ ("LoggedProcess|", "Process exited with exit code %1 (0x%2)."), arguments);
      else if (run->exit_code == -1)
        line = g_strdup (_ ("Process crashed."));
      else
        line = mesh_format (C_ ("LoggedProcess|", "Process crashed with exit code %1 (0x%2)."), arguments);
      emit_log (process, line, MESH_LOG_LAUNCHER);
      if (g_subprocess_get_if_signaled (run->child))
        {
          g_autofree gchar *signal = mesh_format (C_ ("LoggedProcess|", "System exit code description: %1"), (const gchar *const[]){ g_strsignal (g_subprocess_get_term_sig (run->child)), NULL });
          emit_log (process, signal, MESH_LOG_LAUNCHER);
        }
      emit_log (process, _ ("Please note that usually neither the exit code, nor its description are enough to diagnose issues!"),
                MESH_LOG_LAUNCHER);
      emit_log (process, _ ("Always upload the entire log and not just the exit code."), MESH_LOG_LAUNCHER);
    }
  g_clear_pointer (&process->run, run_unref);
  change_state (process, run->result);
}

static void
read_line (GObject *stream, GAsyncResult *result, gpointer data)
{
  OutputReader *reader = data;
  ProcessRun *run = reader->run;
  gsize length;
  g_autofree gchar *line = g_data_input_stream_read_line_finish (G_DATA_INPUT_STREAM (stream), result, &length, NULL);
  if (!line)
    {
      --run->pending_streams;
      finish_if_ready (run);
      run_unref (run);
      g_free (reader);
      return;
    }

  g_autoptr (MeshLoggedProcess) process = g_weak_ref_get (&run->owner);
  if (process)
    {
      g_autoptr (GString) cleaned = g_string_sized_new (length);
      for (gsize i = 0; i < length; ++i)
        if (line[i] != '\r')
          g_string_append_c (cleaned, line[i]);
      g_autofree gchar *text = g_locale_to_utf8 (cleaned->str, cleaned->len, NULL, NULL, NULL);
      if (!text)
        text = g_utf8_make_valid (cleaned->str, cleaned->len);
      emit_log (process, text, reader->level);
    }
  g_data_input_stream_read_line_async (G_DATA_INPUT_STREAM (stream), G_PRIORITY_DEFAULT, NULL, read_line, reader);
}

static void
watch_output (ProcessRun *run, GInputStream *pipe, MeshLogLevel level)
{
  g_autoptr (GDataInputStream) stream = g_data_input_stream_new (pipe);
  OutputReader *reader = g_new (OutputReader, 1);
  *reader = (OutputReader){ run_ref (run), level };
  ++run->pending_streams;
  g_data_input_stream_read_line_async (stream, G_PRIORITY_DEFAULT, NULL, read_line, reader);
}

static void
on_exit (GObject *source, GAsyncResult *result, gpointer data)
{
  ProcessRun *run = data;
  GSubprocess *child = G_SUBPROCESS (source);
  const gboolean success = g_subprocess_wait_finish (child, result, NULL);
  const gboolean exited = success && g_subprocess_get_if_exited (child);
  run->ended = TRUE;
  run->exit_code = -1;
  if (exited)
    run->exit_code = g_subprocess_get_exit_status (child);
  else if (success && g_subprocess_get_if_signaled (child))
    run->exit_code = g_subprocess_get_term_sig (child);
  run->result = run->killed ? MESH_PROCESS_ABORTED : exited ? MESH_PROCESS_FINISHED
                                                            : MESH_PROCESS_CRASHED;
  finish_if_ready (run);
  run_unref (run);
}

gboolean
mesh_logged_process_start (MeshLoggedProcess *process, const gchar *const *argv, const gchar *directory, const gchar *const *environment, GError **error)
{
  if (process->run || process->state == MESH_PROCESS_STARTING)
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_PENDING, "A process is already running");
      return FALSE;
    }

  const GSubprocessFlags flags = G_SUBPROCESS_FLAGS_STDIN_PIPE | G_SUBPROCESS_FLAGS_STDOUT_PIPE |
                                 G_SUBPROCESS_FLAGS_STDERR_PIPE;
  g_autoptr (GSubprocessLauncher) launcher = g_subprocess_launcher_new (flags);
  if (directory && *directory)
    g_subprocess_launcher_set_cwd (launcher, directory);
  if (environment)
    g_subprocess_launcher_set_environ (launcher, (gchar **) environment);

  change_state (process, MESH_PROCESS_STARTING);
  GSubprocess *child = g_subprocess_launcher_spawnv (launcher, argv, error);
  if (!child)
    {
      emit_log (process, _ ("The process failed to start."), MESH_LOG_FATAL);
      change_state (process, MESH_PROCESS_FAILED_TO_START);
      return FALSE;
    }

  ProcessRun *run = g_new0 (ProcessRun, 1);
  g_ref_count_init (&run->references);
  g_weak_ref_init (&run->owner, process);
  run->child = child;
  process->run = run;
  watch_output (run, g_subprocess_get_stdout_pipe (child), MESH_LOG_STDOUT);
  watch_output (run, g_subprocess_get_stderr_pipe (child), MESH_LOG_STDERR);
  g_subprocess_wait_async (child, NULL, on_exit, run_ref (run));
  change_state (process, MESH_PROCESS_RUNNING);
  return TRUE;
}

void
mesh_logged_process_kill (MeshLoggedProcess *process)
{
  if (process->run && !process->run->ended)
    {
      process->run->killed = TRUE;
      g_subprocess_force_exit (process->run->child);
    }
}

void
mesh_logged_process_set_detachable (MeshLoggedProcess *process, gboolean detachable)
{
  process->detachable = detachable;
}

MeshProcessState
mesh_logged_process_state (MeshLoggedProcess *process)
{
  return process->state;
}

gint
mesh_logged_process_exit_code (MeshLoggedProcess *process)
{
  return process->exit_code;
}

gint64
mesh_logged_process_id (MeshLoggedProcess *process)
{
  const gchar *id = process->run ? g_subprocess_get_identifier (process->run->child) : NULL;
  return id ? g_ascii_strtoll (id, NULL, 10) : 0;
}

GOutputStream *
mesh_logged_process_stdin (MeshLoggedProcess *process)
{
  return process->run ? g_subprocess_get_stdin_pipe (process->run->child) : NULL;
}
