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

#include "mesh-jprofiler.h"

#include "mesh-base-external-tool.h"
#include "mesh-file-system.h"
#include "mesh-i18n.h"

#ifdef G_OS_WIN32
#define JPENABLE "jpenable.exe"
#else
#define JPENABLE "jpenable"
#endif

void
mesh_jprofiler_register_settings (MeshSettings *settings)
{
  mesh_settings_register_key (settings, "JProfilerPath", g_variant_new_string (""));
  mesh_settings_register_key (settings, "JProfilerPort", g_variant_new_int32 (42042));
}

gboolean
mesh_jprofiler_check (const gchar *path, GError **error)
{
  if (!path || !*path)
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT, C_ ("JavaProfiler", "Empty path"));
      return FALSE;
    }
  if (!mesh_external_tool_check_directory (path, error))
    return FALSE;
  g_autofree gchar *directory = g_build_filename (path, "bin", NULL);
  g_autofree gchar *launcher = g_build_filename (directory, "jprofiler", NULL);
  g_autofree gchar *windows_launcher = g_build_filename (directory, "jprofiler.exe", NULL);
  g_autofree gchar *agent = g_build_filename (directory, "agent.jar", NULL);
  g_autofree gchar *enable = g_build_filename (directory, JPENABLE, NULL);
  if ((g_file_test (launcher, G_FILE_TEST_IS_REGULAR) || g_file_test (windows_launcher, G_FILE_TEST_IS_REGULAR)) &&
      g_file_test (agent, G_FILE_TEST_IS_REGULAR) && g_file_test (enable, G_FILE_TEST_IS_REGULAR) &&
      g_file_test (enable, G_FILE_TEST_IS_EXECUTABLE))
    return TRUE;
  g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, C_ ("JavaProfiler", "Invalid JProfiler install"));
  return FALSE;
}

static GStrv
prepare (MeshSettings *settings, gint64 pid, gchar **ready, GError **error)
{
  g_autofree gchar *path = mesh_external_tool_path (settings, "JProfilerPath");
  if (!mesh_jprofiler_check (path, error))
    return NULL;
  g_autoptr (GVariant) value = mesh_settings_get (settings, "JProfilerPort");
  g_autofree gchar *text = value && g_variant_is_of_type (value, G_VARIANT_TYPE_STRING)
                               ? g_variant_dup_string (value, NULL)
                           : value ? g_variant_print (value, FALSE)
                                   : g_strdup ("42042");
  guint64 port;
  if (!g_ascii_string_to_unsigned (g_strstrip (text), 10, 1, 65535, &port, NULL))
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT, _ ("Invalid JProfiler port"));
      return NULL;
    }

  g_autofree gchar *root = mesh_fs_absolute (path);
  GStrv argv = g_new0 (gchar *, 7);
  argv[0] = g_build_filename (root, "bin", JPENABLE, NULL);
  argv[1] = g_strdup ("-d");
  argv[2] = g_strdup_printf ("%" G_GINT64_FORMAT, pid);
  argv[3] = g_strdup ("--gui");
  argv[4] = g_strdup ("-p");
  argv[5] = g_strdup_printf ("%" G_GUINT64_FORMAT, port);
  *ready = mesh_format (C_ ("JProfiler|", "Listening on port: %1"), (const gchar *const[]){ argv[5], NULL });
  return argv;
}

MeshProfiler *
mesh_jprofiler_new (MeshSettings *settings)
{
  mesh_jprofiler_register_settings (settings);
  return mesh_profiler_new (settings, prepare);
}
