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

#include "mesh-mcedit-tool.h"

#include "mesh-base-external-tool.h"
#include "mesh-desktop-services.h"
#include "mesh-file-system.h"
#include "mesh-i18n.h"

void
mesh_mcedit_register_settings (MeshSettings *settings)
{
  mesh_settings_register_key (settings, "MCEditPath", g_variant_new_string (""));
}

gchar *
mesh_mcedit_program_path (const gchar *path, GError **error)
{
  if (!mesh_external_tool_check_directory (path, error))
    return NULL;
  g_autofree gchar *root = mesh_fs_absolute (path);
#ifdef __APPLE__
  g_autofree gchar *contents = g_build_filename (root, "Contents", "Info.plist", NULL);
  if (g_file_test (contents, G_FILE_TEST_IS_REGULAR))
    return g_steal_pointer (&root);
#else
#ifdef G_OS_WIN32
  const gchar *candidates[] = { "mcedit.exe", "mcedit2.exe" };
#else
  const gchar *candidates[] = { "mcedit.sh", "mcedit.py" };
#endif
  for (guint i = 0; i < G_N_ELEMENTS (candidates); ++i)
    {
      g_autofree gchar *candidate = g_build_filename (root, candidates[i], NULL);
      if (g_file_test (candidate, G_FILE_TEST_IS_REGULAR) && g_file_test (candidate, G_FILE_TEST_IS_EXECUTABLE))
        return g_steal_pointer (&candidate);
    }
#endif
  g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_NOT_FOUND, C_ ("MCEdit", "Path does not seem to be a MCEdit path"));
  return NULL;
}

gboolean
mesh_mcedit_check (const gchar *path, GError **error)
{
  g_autofree gchar *program = mesh_mcedit_program_path (path, error);
  return program != NULL;
}

gboolean
mesh_mcedit_open_world (MeshSettings *settings, const gchar *world, GError **error)
{
  g_autofree gchar *path = mesh_external_tool_path (settings, "MCEditPath");
  g_autofree gchar *program = mesh_mcedit_program_path (path, error);
  if (!program)
    return FALSE;
  if (!world || !*world)
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT, "Missing Minecraft world path");
      return FALSE;
    }
  g_autofree gchar *full_world = mesh_fs_absolute (world);
#ifdef __APPLE__
  const gchar *argv[] = { "/usr/bin/open", "-a", program, full_world, NULL };
  return mesh_desktop_run (argv, program, NULL, error);
#else
  g_autofree gchar *directory = g_path_get_dirname (program);
  return mesh_desktop_open_with (program, full_world, directory, NULL, error);
#endif
}
