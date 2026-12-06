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

#include "mesh-desktop-services.h"

#include <errno.h>

#include <glib/gstdio.h>

#ifdef G_OS_UNIX
#include <unistd.h>
#endif

#ifdef G_OS_WIN32
#include <windows.h>
#endif

#if !defined(__linux__) && !defined(__FreeBSD__)
#include <gdk/gdk.h>
#endif

#ifdef G_OS_UNIX
static void
detach_from_terminal (gpointer data)
{
  (void) data;
  setsid ();
}
#endif

gboolean
mesh_desktop_run (const gchar *const *argv, const gchar *working_directory, gint64 *pid, GError **error)
{
  if (!argv || !argv[0] || !*argv[0])
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT, "Missing application executable");
      return FALSE;
    }

  GPid child;
  const gchar *directory = working_directory && *working_directory ? working_directory : NULL;
#ifdef G_OS_UNIX
  GSpawnChildSetupFunc child_setup = detach_from_terminal;
#else
  GSpawnChildSetupFunc child_setup = NULL;
#endif
  if (!g_spawn_async (directory, (gchar **) argv, NULL, G_SPAWN_SEARCH_PATH | G_SPAWN_CHILD_INHERITS_STDIN,
                      child_setup, NULL, pid ? &child : NULL, error))
    return FALSE;

  if (pid)
    {
#ifdef G_OS_WIN32
      *pid = GetProcessId (child);
#else
      *pid = child;
#endif
      g_spawn_close_pid (child);
    }
  return TRUE;
}

gboolean
mesh_desktop_open_with (const gchar *application, const gchar *path, const gchar *working_directory, gint64 *pid, GError **error)
{
  if (!path || !*path)
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT, "Missing file path");
      return FALSE;
    }
  const gchar *argv[] = { application, path, NULL };
  return mesh_desktop_run (argv, working_directory, pid, error);
}

gboolean
mesh_desktop_open_uri (const gchar *uri, GError **error)
{
  if (!uri || !*uri)
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT, "Missing URI");
      return FALSE;
    }
#if defined(__linux__) || defined(__FreeBSD__)
  const gchar *argv[] = { "xdg-open", uri, NULL };
  return mesh_desktop_run (argv, NULL, NULL, error);
#else
  GdkDisplay *display = gdk_display_get_default ();
  g_autoptr (GAppLaunchContext) context = NULL;
  if (display)
    context = G_APP_LAUNCH_CONTEXT (gdk_display_get_app_launch_context (display));
  return g_app_info_launch_default_for_uri (uri, context, error);
#endif
}

gboolean
mesh_desktop_open_file (const gchar *path, GError **error)
{
  if (!path || !*path)
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT, "Missing file path");
      return FALSE;
    }
  g_autoptr (GFile) file = g_file_new_for_path (path);
  g_autofree gchar *uri = g_file_get_uri (file);
  return mesh_desktop_open_uri (uri, error);
}

gboolean
mesh_desktop_open_directory (const gchar *path, GError **error)
{
  if (!path || !*path)
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT, "Missing directory path");
      return FALSE;
    }
  if (g_mkdir_with_parents (path, 0777) != 0)
    {
      const gint code = errno;
      g_autofree gchar *display_path = g_filename_display_name (path);
      g_set_error (error, G_IO_ERROR, g_io_error_from_errno (code), "%s: %s", display_path, g_strerror (code));
      return FALSE;
    }
  return mesh_desktop_open_file (path, error);
}
