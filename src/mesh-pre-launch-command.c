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

#include "mesh-pre-launch-command.h"
#include "mesh-commandline.h"
#include "mesh-i18n.h"
#include "mesh-java-utils.h"
#include "mesh-launch-task.h"
#include "mesh-logged-process.h"

typedef struct
{
  MeshLoggedProcess *process;
  gchar **argv;
  gchar *directory;
  GBytes *initial_input;
  GBytes *activation_input;
  MeshLaunchProcessPrepare prepare;
  gpointer prepare_data;
  GDestroyNotify prepare_destroy;
  GError *input_error;
  gboolean post_exit;
  gboolean game;
  gboolean aborting;
} Command;

static void
command_free (gpointer data)
{
  Command *command = data;
  g_clear_object (&command->process);
  g_clear_pointer (&command->initial_input, g_bytes_unref);
  g_clear_pointer (&command->activation_input, g_bytes_unref);
  if (command->prepare_destroy)
    command->prepare_destroy (command->prepare_data);
  g_clear_error (&command->input_error);
  g_strfreev (command->argv);
  g_free (command->directory);
  g_free (command);
}

static void
publish_log (MeshLoggedProcess *process, const gchar *text, gint level, MeshLaunchStep *step)
{
  (void) process;
  mesh_launch_step_log (step, level, text);
}

static void
state_changed (MeshLoggedProcess *process, gint state, MeshLaunchStep *step)
{
  Command *command = g_object_get_data (G_OBJECT (step), "command");
  MeshLaunchTask *launch = mesh_launch_step_owner (step);
  if (state == MESH_PROCESS_RUNNING)
    {
      if (command->game)
        {
          const gint64 pid = mesh_logged_process_id (process);
          g_autofree gchar *message = g_strdup_printf ("Minecraft process ID: %" G_GINT64_FORMAT, pid);
          mesh_launch_task_set_pid (launch, pid);
          mesh_instance_set_last_launch (mesh_launch_task_instance (launch), g_get_real_time () / 1000, NULL);
          mesh_launch_step_log (step, MESH_LOG_LAUNCHER, message);
        }
      return;
    }
  if (state != MESH_PROCESS_FINISHED && state != MESH_PROCESS_CRASHED && state != MESH_PROCESS_ABORTED)
    return;
  if (command->game)
    mesh_launch_task_set_pid (launch, -1);
  const gint code = mesh_logged_process_exit_code (process);
  if (command->aborting)
    mesh_task_aborted (MESH_TASK (step));
  else if (command->input_error)
    mesh_task_fail (MESH_TASK (step), command->input_error);
  else if (state == MESH_PROCESS_FINISHED && code == 0)
    {
      if (!command->game)
        {
          const gchar *message = command->post_exit ? C_ ("PostLaunchCommand|", "Post-Launch command ran successfully.\n\n") : C_ ("PreLaunchCommand|", "Pre-Launch command ran successfully.\n\n");
          mesh_launch_step_log (step, MESH_LOG_LAUNCHER, message);
        }
      mesh_task_succeed (MESH_TASK (step));
    }
  else
    {
      g_autofree gchar *number = g_strdup_printf ("%d", code);
      const gchar *arguments[] = { number, NULL };
      g_autofree gchar *reason = command->game ? mesh_format (C_ ("LaunchTask", "Minecraft failed with code %1.\n\n"), arguments) : command->post_exit ? mesh_format (C_ ("PostLaunchCommand|", "Post-Launch command failed with code %1.\n\n"), arguments)
                                                                                                                                                       : mesh_format (C_ ("PreLaunchCommand|", "Pre-Launch command failed with code %1.\n\n"), arguments);
      mesh_launch_step_log (step, MESH_LOG_FATAL, reason);
      mesh_task_fail_message (MESH_TASK (step), reason);
    }
}

typedef struct
{
  MeshLaunchStep *step;
  MeshLoggedProcess *process;
  gboolean awaiting_activation;
} Input;

static void
input_sent (GObject *stream, GAsyncResult *result, gpointer data)
{
  g_autofree Input *input = data;
  g_autoptr (MeshLaunchStep) step = input->step;
  g_autoptr (MeshLoggedProcess) process = input->process;
  Command *command = g_object_get_data (G_OBJECT (step), "command");
  g_autoptr (GError) error = NULL;
  const gboolean written = g_output_stream_write_all_finish (G_OUTPUT_STREAM (stream), result, NULL, &error);
  if (command->process != process || mesh_task_state (MESH_TASK (step)) != MESH_TASK_RUNNING)
    return;
  if (!written)
    {
      command->input_error = g_steal_pointer (&error);
      mesh_launch_step_log (step, MESH_LOG_FATAL, command->input_error->message);
      mesh_logged_process_kill (process);
    }
  else if (input->awaiting_activation)
    mesh_launch_step_ready (step);
}

static void
send_input (MeshLaunchStep *step, Command *command, GBytes *bytes, gboolean awaiting_activation)
{
  GOutputStream *stream = mesh_logged_process_stdin (command->process);
  gsize length;
  const guint8 *buffer = g_bytes_get_data (bytes, &length);
  Input *input = g_new (Input, 1);
  *input = (Input){ g_object_ref (step), g_object_ref (command->process), awaiting_activation };
  g_output_stream_write_all_async (stream, buffer, length, G_PRIORITY_DEFAULT,
                                   mesh_task_cancellable (MESH_TASK (step)), input_sent, input);
}

static void
run (MeshLaunchStep *step, gpointer data)
{
  Command *command = data;
  MeshLaunchTask *launch = mesh_launch_step_owner (step);
  MeshInstance *instance = mesh_launch_task_instance (launch);
  g_auto (GStrv) arguments = NULL;
  if (command->prepare)
    {
      g_clear_pointer (&command->argv, g_strfreev);
      g_clear_pointer (&command->directory, g_free);
      g_clear_pointer (&command->initial_input, g_bytes_unref);
      g_clear_pointer (&command->activation_input, g_bytes_unref);
      g_autoptr (GError) error = NULL;
      if (!command->prepare (step, command->prepare_data, &command->argv, &command->directory,
                             &command->initial_input, &command->activation_input, &error))
        {
          mesh_task_fail (MESH_TASK (step), error);
          return;
        }
    }
  const gchar *const *argv = (const gchar *const *) command->argv;

  command->aborting = FALSE;
  g_clear_error (&command->input_error);
  if (!command->game)
    {
      if (command->post_exit)
        mesh_instance_record_playtime (instance);
      g_autofree gchar *configured = mesh_instance_setting_string (instance,
                                                                   command->post_exit ? "PostExitCommand" : "PreLaunchCommand", "");
      g_autofree gchar *expanded = mesh_launch_task_substitute (launch, configured);
      if (!*g_strstrip (expanded))
        {
          mesh_task_succeed (MESH_TASK (step));
          return;
        }
      const gchar *message_args[] = { expanded, NULL };
      g_autofree gchar *line = command->post_exit ? mesh_format (C_ ("PostLaunchCommand|", "Running Post-Launch command: %1"), message_args) : mesh_format (C_ ("PreLaunchCommand|", "Running Pre-Launch command: %1"), message_args);
      mesh_launch_step_log (step, MESH_LOG_LAUNCHER, line);
      arguments = mesh_command_split (expanded);
      argv = (const gchar *const *) arguments;
    }

  if (!argv || !argv[0] || !*argv[0])
    {
      mesh_task_fail_message (MESH_TASK (step), "Invalid launch command");
      return;
    }
  if (mesh_task_state (MESH_TASK (step)) != MESH_TASK_RUNNING)
    return;
  g_auto (GStrv) env = mesh_instance_environment (instance);
  if (!env || !*env)
    {
      g_strfreev (g_steal_pointer (&env));
      env = mesh_java_clean_environment (NULL);
    }
  g_clear_object (&command->process);
  command->process = mesh_logged_process_new ();
  mesh_logged_process_set_detachable (command->process, command->game);
  g_signal_connect_object (command->process, "log", G_CALLBACK (publish_log), step, G_CONNECT_DEFAULT);
  g_signal_connect_object (command->process, "state-changed", G_CALLBACK (state_changed), step, G_CONNECT_DEFAULT);
  g_autoptr (GError) error = NULL;
  if (!mesh_logged_process_start (command->process, argv, command->directory, (const gchar *const *) env, &error))
    {
      mesh_launch_step_log (step, MESH_LOG_FATAL, error->message);
      mesh_task_fail (MESH_TASK (step), error);
      return;
    }
  if (command->aborting)
    return;
  if (command->initial_input)
    send_input (step, command, command->initial_input, command->activation_input != NULL);
  else if (command->activation_input)
    mesh_launch_step_ready (step);
}

static void
proceed (MeshLaunchStep *step, gpointer data)
{
  Command *command = data;
  if (command->activation_input && command->process && mesh_logged_process_stdin (command->process))
    send_input (step, command, command->activation_input, FALSE);
}

static gboolean
abort_step (MeshLaunchStep *step, gpointer data)
{
  Command *command = data;
  command->aborting = TRUE;
  g_cancellable_cancel (mesh_task_cancellable (MESH_TASK (step)));
  if (command->process && mesh_logged_process_state (command->process) == MESH_PROCESS_RUNNING)
    mesh_logged_process_kill (command->process);
  else
    mesh_task_aborted (MESH_TASK (step));
  return TRUE;
}

static MeshLaunchStep *
new_step (Command *command)
{
  const MeshLaunchStepOps ops = { .execute = run, .proceed = proceed, .abort = abort_step };
  MeshLaunchStep *step = mesh_launch_step_new (&ops, command, command_free);
  g_object_set_data (G_OBJECT (step), "command", command);
  return step;
}

MeshLaunchStep *
mesh_launch_game_process_new (const MeshLaunchProcessOptions *options)
{
  Command *command = g_new0 (Command, 1);
  command->game = TRUE;
  command->directory = g_strdup (options->working_directory);
  command->argv = g_strdupv ((gchar **) options->argv);
  command->initial_input = options->initial_input ? g_bytes_ref (options->initial_input) : NULL;
  command->activation_input = options->activation_input ? g_bytes_ref (options->activation_input) : NULL;
  return new_step (command);
}

MeshLaunchStep *
mesh_launch_game_process_deferred_new (MeshLaunchProcessPrepare prepare, gpointer data, GDestroyNotify destroy)
{
  g_return_val_if_fail (prepare != NULL, NULL);
  Command *command = g_new0 (Command, 1);
  command->game = TRUE;
  command->prepare = prepare;
  command->prepare_data = data;
  command->prepare_destroy = destroy;
  return new_step (command);
}

MeshLaunchStep *
mesh_launch_command_new (const gchar *directory, gboolean post_exit)
{
  Command *command = g_new0 (Command, 1);
  command->directory = g_strdup (directory);
  command->post_exit = post_exit;
  return new_step (command);
}

MeshLaunchStep *
mesh_launch_pre_command_new (const gchar *directory)
{
  return mesh_launch_command_new (directory, FALSE);
}
