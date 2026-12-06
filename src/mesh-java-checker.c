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

#include "mesh-java-checker.h"
#include "mesh-commandline.h"
#include "mesh-java-utils.h"

typedef struct
{
  GSubprocess *process;
  MeshJavaCheckResult *result;
  GSource *timer;
  gulong cancel_handler;
  GCancellable *cancellable;
} JavaCheck;

void
mesh_java_check_result_free (MeshJavaCheckResult *result)
{
  if (!result)
    return;
  g_free (result->path);
  g_free (result->architecture);
  mesh_java_version_clear (&result->version);
  g_free (result->vendor);
  g_free (result->stdout_log);
  g_free (result->stderr_log);
  g_free (result);
}

static void
check_free (gpointer data)
{
  JavaCheck *check = data;
  if (check->timer)
    {
      g_source_destroy (check->timer);
      g_source_unref (check->timer);
    }
  if (check->cancel_handler)
    g_cancellable_disconnect (check->cancellable, check->cancel_handler);
  g_clear_object (&check->cancellable);
  g_clear_object (&check->process);
  mesh_java_check_result_free (check->result);
  g_free (check);
}

static gchar *
format_architecture (const gchar *arch)
{
  const gchar *const x86[] = { "x86", "i386", "i486", "i586", "i686", NULL };
  if (g_strv_contains (x86, arch))
    return g_strdup ("x86");
  if (g_str_equal (arch, "x86_64") || g_str_equal (arch, "amd64"))
    return g_strdup ("amd64");
  if (g_str_equal (arch, "aarch64") || g_str_equal (arch, "arm64"))
    return g_strdup ("aarch64");
  return g_strdup_printf ("Unknown(%s)", arch);
}

static void
parse_output (MeshJavaCheckResult *result)
{
  g_auto (GStrv) lines = g_strsplit (result->stdout_log, "\n", -1);
  const gchar *arch = NULL;
  const gchar *version = NULL;
  const gchar *vendor = NULL;
  for (gchar **line = lines; *line; ++line)
    {
      gchar *text = g_strstrip (*line);
      if (strstr (text, "/bedrock/strata"))
        continue;
      gchar *value = strchr (text, '=');
      if (!value || !value[1] || strchr (value + 1, '='))
        continue;
      *value++ = 0;
      if (g_str_equal (text, "os.arch"))
        arch = value;
      else if (g_str_equal (text, "java.version"))
        version = value;
      else if (g_str_equal (text, "java.vendor"))
        vendor = value;
    }
  if (!arch || !version || !vendor)
    {
      result->validity = MESH_JAVA_CHECK_INVALID_DATA;
      return;
    }
  result->architecture = format_architecture (arch);
  result->version = mesh_java_version_parse (version);
  result->vendor = g_strdup (vendor);
  result->validity = MESH_JAVA_CHECK_VALID;
}

static gchar *
log_text (GBytes *bytes)
{
  gsize length = 0;
  const gchar *raw = bytes ? g_bytes_get_data (bytes, &length) : NULL;
  if (!length)
    return g_strdup ("");
  g_autofree gchar *locale = g_locale_to_utf8 (raw, length, NULL, NULL, NULL);
  if (!locale)
    locale = g_utf8_make_valid (raw, length);
  g_auto (GStrv) lines = g_strsplit (locale, "\r", -1);
  return g_strjoinv ("", lines);
}

static gboolean
timeout_check (gpointer data)
{
  JavaCheck *check = data;
  g_subprocess_force_exit (check->process);
  return G_SOURCE_REMOVE;
}

static void
cancel_check (GCancellable *cancellable, gpointer data)
{
  (void) cancellable;
  g_subprocess_force_exit (data);
}

static void
checked (GObject *source, GAsyncResult *async, gpointer data)
{
  g_autoptr (GTask) task = data;
  JavaCheck *check = g_task_get_task_data (task);
  g_source_destroy (check->timer);
  g_autoptr (GBytes) out = NULL;
  g_autoptr (GBytes) err = NULL;
  g_autoptr (GError) error = NULL;
  GSubprocess *process = G_SUBPROCESS (source);
  if (!g_subprocess_communicate_finish (process, async, &out, &err, &error))
    {
      g_task_return_error (task, g_steal_pointer (&error));
      return;
    }
  check->result->stdout_log = log_text (out);
  check->result->stderr_log = log_text (err);
  if (g_subprocess_get_if_exited (process) && g_subprocess_get_exit_status (process) != 1)
    parse_output (check->result);
  g_task_return_pointer (task, g_steal_pointer (&check->result), (GDestroyNotify) mesh_java_check_result_free);
}

void
mesh_java_check_async (const MeshJavaCheckOptions *options, GCancellable *cancellable, GAsyncReadyCallback callback, gpointer data)
{
  g_autoptr (GTask) task = g_task_new (NULL, cancellable, callback, data);
  g_task_set_source_tag (task, mesh_java_check_async);
  if (g_task_return_error_if_cancelled (task))
    return;
  if (!options || !options->path || !*options->path)
    {
      g_task_return_new_error (task, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT, "Java executable is missing");
      return;
    }
  g_autofree gchar *detected_jar = NULL;
  const gchar *checker_jar = options->checker_jar;
  if (!checker_jar || !*checker_jar)
    checker_jar = detected_jar = mesh_java_find_checker_jar (options->launcher_binary_directory);
  if (!checker_jar)
    {
      g_task_return_new_error (task, G_IO_ERROR, G_IO_ERROR_NOT_FOUND, "Java checker JAR is missing");
      return;
    }
  g_autoptr (GPtrArray) args = g_ptr_array_new_with_free_func (g_free);
  g_ptr_array_add (args, g_strdup (options->path));
  if (options->args && *options->args)
    {
      g_auto (GStrv) extra = mesh_command_split (options->args);
      for (gchar **arg = extra; *arg; ++arg)
        g_ptr_array_add (args, g_strdup (*arg));
    }
  if (options->minimum_memory)
    g_ptr_array_add (args, g_strdup_printf ("-Xms%dm", options->minimum_memory));
  if (options->maximum_memory)
    g_ptr_array_add (args, g_strdup_printf ("-Xmx%dm", options->maximum_memory));
  if (options->permgen && options->permgen != 64)
    g_ptr_array_add (args, g_strdup_printf ("-XX:PermSize=%dm", options->permgen));
  g_ptr_array_add (args, g_strdup ("-jar"));
  g_ptr_array_add (args, g_strdup (checker_jar));
  g_ptr_array_add (args, NULL);

  g_autoptr (GSubprocessLauncher) launcher = g_subprocess_launcher_new (
      G_SUBPROCESS_FLAGS_STDOUT_PIPE | G_SUBPROCESS_FLAGS_STDERR_PIPE);
  g_auto (GStrv) environment = mesh_java_clean_environment (options->launcher_binary_directory);
  g_subprocess_launcher_set_environ (launcher, environment);
  g_autoptr (GError) error = NULL;
  GSubprocess *process = g_subprocess_launcher_spawnv (launcher, (const gchar *const *) args->pdata, &error);
  if (!process)
    {
      g_task_return_error (task, g_steal_pointer (&error));
      return;
    }
  JavaCheck *check = g_new0 (JavaCheck, 1);
  check->process = process;
  check->cancellable = cancellable ? g_object_ref (cancellable) : NULL;
  check->result = g_new0 (MeshJavaCheckResult, 1);
  check->result->path = g_strdup (options->path);
  check->result->id = options->id;
  check->timer = g_timeout_source_new_seconds (15);
  g_source_set_callback (check->timer, timeout_check, check, NULL);
  g_source_attach (check->timer, g_task_get_context (task));
  if (cancellable)
    check->cancel_handler = g_cancellable_connect (cancellable, G_CALLBACK (cancel_check), process, NULL);
  g_task_set_task_data (task, check, check_free);
  g_subprocess_communicate_async (process, NULL, cancellable, checked, g_object_ref (task));
}

MeshJavaCheckResult *
mesh_java_check_finish (GAsyncResult *result, GError **error)
{
  return g_task_propagate_pointer (G_TASK (result), error);
}
