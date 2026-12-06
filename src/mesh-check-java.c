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

#include "mesh-check-java.h"
#include "mesh-file-system.h"
#include "mesh-java-checker.h"
#include "mesh-launch-task.h"

typedef struct
{
  gchar *jar;
  gchar *directory;
} Check;

static void
check_free (gpointer data)
{
  Check *check = data;
  g_free (check->jar);
  g_free (check->directory);
  g_free (check);
}

static const gchar *
architecture (void)
{
#if defined(__aarch64__) || defined(_M_ARM64)
  return "aarch64";
#elif defined(__x86_64__) || defined(_M_X64)
  return "amd64";
#elif defined(__i386__) || defined(_M_IX86)
  return "x86";
#else
  return NULL;
#endif
}

static void
print_java (MeshLaunchStep *step, const gchar *version, const gchar *arch, const gchar *vendor)
{
  g_autofree gchar *info = g_strdup_printf ("Java is version %s, using %s architecture, from %s.\n\n", version, arch, vendor);
  mesh_launch_step_log (step, MESH_LOG_LAUNCHER, info);
  const gchar *native_arch = architecture ();
  if (native_arch && !g_str_equal (native_arch, arch))
    mesh_launch_step_log (step, MESH_LOG_ERROR,
                          "Your Java architecture is not matching your system architecture. You might want to use a different Java version.\n\n");
}

typedef struct
{
  MeshLaunchStep *step;
  gint64 timestamp;
} ProbeResult;

static void
checked (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) source;
  g_autofree ProbeResult *probe = data;
  g_autoptr (MeshLaunchStep) step = probe->step;
  g_autoptr (GError) error = NULL;
  g_autoptr (MeshJavaCheckResult) info = mesh_java_check_finish (result, &error);
  if (g_error_matches (error, G_IO_ERROR, G_IO_ERROR_CANCELLED))
    {
      mesh_task_aborted (MESH_TASK (step));
      return;
    }
  if (!info || info->validity == MESH_JAVA_CHECK_ERROR)
    {
      mesh_launch_step_log (step, MESH_LOG_ERROR, "Could not start java:");
      mesh_launch_step_log (step, MESH_LOG_ERROR, info ? info->stderr_log : error->message);
      mesh_launch_step_log (step, MESH_LOG_LAUNCHER, "\nCheck your MeshMC Java settings.");
      mesh_task_fail_message (MESH_TASK (step), "Could not start java!");
      return;
    }
  if (info->validity == MESH_JAVA_CHECK_INVALID_DATA)
    {
      mesh_launch_step_log (step, MESH_LOG_ERROR, "Java checker returned some invalid data MeshMC doesn't understand:");
      mesh_launch_step_log (step, MESH_LOG_WARNING, info->stdout_log);
      mesh_launch_step_log (step, MESH_LOG_LAUNCHER, "\nMinecraft might not start properly.");
    }
  else
    {
      MeshInstance *instance = mesh_launch_task_instance (mesh_launch_step_owner (step));
      print_java (step, info->version.text, info->architecture, info->vendor);
      if (mesh_instance_set_setting (instance, "JavaVersion", g_variant_new_string (info->version.text), NULL) &&
          mesh_instance_set_setting (instance, "JavaArchitecture", g_variant_new_string (info->architecture), NULL) &&
          mesh_instance_set_setting (instance, "JavaVendor", g_variant_new_string (info->vendor), NULL))
        mesh_instance_set_setting (instance, "JavaTimestamp", g_variant_new_int64 (probe->timestamp), NULL);
    }
  mesh_task_succeed (MESH_TASK (step));
}

static void
run (MeshLaunchStep *step, gpointer data)
{
  Check *check = data;
  MeshInstance *instance = mesh_launch_task_instance (mesh_launch_step_owner (step));
  g_autofree gchar *configured = mesh_instance_setting_string (instance, "JavaPath", "");
  g_autofree gchar *path = mesh_fs_resolve_executable (configured);
  if (!path)
    {
      const gboolean overridden = mesh_instance_setting_boolean (instance, "OverrideJava") ||
                                  mesh_instance_setting_boolean (instance, "OverrideJavaLocation");
      g_autofree gchar *reason = g_strdup_printf (
          overridden ? "The Java binary \"%s\" couldn't be found. Check the instance's Java path override." : "The Java binary \"%s\" couldn't be found. Check Java in the launcher settings.", configured);
      mesh_launch_step_log (step, MESH_LOG_WARNING, reason);
      mesh_task_fail_message (MESH_TASK (step), "Java path is not valid.");
      return;
    }
  g_autofree gchar *line = g_strdup_printf ("Java path is:\n%s\n\n", path);
  mesh_launch_step_log (step, MESH_LOG_LAUNCHER, line);
  g_autoptr (GFile) file = g_file_new_for_path (path);
  g_autoptr (GFileInfo) info = g_file_query_info (file, "time::modified,time::modified-usec", G_FILE_QUERY_INFO_NONE, NULL, NULL);
  const gint64 timestamp = info ? (gint64) g_file_info_get_attribute_uint64 (info, G_FILE_ATTRIBUTE_TIME_MODIFIED) * 1000 +
                                      g_file_info_get_attribute_uint32 (info, G_FILE_ATTRIBUTE_TIME_MODIFIED_USEC) / 1000
                                : 0;
  g_autofree gchar *version = mesh_instance_setting_string (instance, "JavaVersion", "");
  g_autofree gchar *arch = mesh_instance_setting_string (instance, "JavaArchitecture", "");
  g_autofree gchar *vendor = mesh_instance_setting_string (instance, "JavaVendor", "");
  if (timestamp && timestamp == mesh_instance_setting_integer (instance, "JavaTimestamp") && *version && *arch && *vendor)
    {
      print_java (step, version, arch, vendor);
      mesh_task_succeed (MESH_TASK (step));
      return;
    }
  mesh_launch_step_log (step, MESH_LOG_LAUNCHER, "Checking Java version...");
  MeshJavaCheckOptions options = { .path = path, .checker_jar = check->jar, .launcher_binary_directory = check->directory };
  ProbeResult *probe = g_new (ProbeResult, 1);
  *probe = (ProbeResult){ g_object_ref (step), timestamp };
  mesh_java_check_async (&options, mesh_task_cancellable (MESH_TASK (step)), checked, probe);
}

static gboolean
cancel (MeshLaunchStep *step, gpointer data)
{
  (void) data;
  g_cancellable_cancel (mesh_task_cancellable (MESH_TASK (step)));
  return TRUE;
}

MeshLaunchStep *
mesh_launch_check_java_new (const gchar *checker_jar, const gchar *binary_directory)
{
  Check *check = g_new0 (Check, 1);
  check->jar = g_strdup (checker_jar);
  check->directory = g_strdup (binary_directory);
  const MeshLaunchStepOps ops = { .execute = run, .abort = cancel };
  return mesh_launch_step_new (&ops, check, check_free);
}
