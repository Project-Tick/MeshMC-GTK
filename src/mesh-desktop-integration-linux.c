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

#include <glib/gstdio.h>

#include "mesh-desktop-integration.h"
#include "mesh-file-system.h"
#include "mesh-i18n.h"

static const gchar desktop_id[] = "org.gnome.gitlab.msduman.MeshMC";
static const gchar desktop_file[] = "org.gnome.gitlab.msduman.MeshMC.desktop";
static const gchar desktop_icon[] = "org.gnome.gitlab.msduman.MeshMC.svg";
static const gchar group[] = "Desktop Entry";
static const gchar root_key[] = "X-MeshMC-Root";

const gchar *
mesh_desktop_application_id (void)
{
  return desktop_id;
}

void
mesh_desktop_menu_status_clear (MeshMenuStatus *status)
{
  g_clear_pointer (&status->why, g_free);
  g_clear_pointer (&status->other, g_free);
}

static const gchar *
data_home (const MeshMenuLocations *locations)
{
  return locations && locations->data_home ? locations->data_home : g_get_user_data_dir ();
}

static gchar *
entry_path (const MeshMenuLocations *locations)
{
  return g_build_filename (data_home (locations), "applications", desktop_file, NULL);
}

static gchar *
icon_path (const MeshMenuLocations *locations)
{
  return g_build_filename (data_home (locations), "icons", "hicolor", "scalable", "apps", desktop_icon, NULL);
}

static gchar *
start_script (const gchar *root)
{
  return g_build_filename (root, "MeshMC", NULL);
}

static gboolean
same_path (const gchar *a, const gchar *b)
{
  g_autoptr (GFile) left = g_file_new_for_path (a);
  g_autoptr (GFile) right = g_file_new_for_path (b);
  return g_file_equal (left, right);
}

static gboolean
packaged (const MeshMenuLocations *locations)
{
  const gchar *const *folders = locations && locations->system_data_dirs ? locations->system_data_dirs : g_get_system_data_dirs ();
  for (const gchar *const *dir = folders; *dir; ++dir)
    {
      g_autofree gchar *file = g_build_filename (*dir, "applications", desktop_file, NULL);
      if (!same_path (*dir, data_home (locations)) && g_file_test (file, G_FILE_TEST_IS_REGULAR))
        return TRUE;
    }
  return FALSE;
}

static gchar *
unavailable (const gchar *root, const MeshMenuLocations *locations)
{
  const gchar *temporary = locations && locations->temporary_directory ? locations->temporary_directory : g_get_tmp_dir ();
  g_autoptr (GFile) root_file = g_file_new_for_path (root);
  g_autoptr (GFile) temp_file = g_file_new_for_path (temporary);
  g_autofree gchar *folded = g_ascii_strdown (root, -1);
  if (g_file_equal (root_file, temp_file) || g_file_has_prefix (root_file, temp_file) ||
      strstr (root, "/TempState/") || strstr (folded, "rar$"))
    return g_strdup (_ ("This copy of MeshMC is in a temporary folder."));

  g_autofree gchar *script = start_script (root);
  if (!(g_file_test (script, G_FILE_TEST_IS_REGULAR) && g_file_test (script, G_FILE_TEST_IS_EXECUTABLE)))
    return mesh_format (C_ ("DesktopIntegration", "This copy of MeshMC has no start script (%1)."), (const gchar *const[]){ script, NULL });
  return NULL;
}

static gboolean
read_owner (const gchar *path, gchar **owner)
{
  g_autoptr (GKeyFile) key_file = g_key_file_new ();
  if (!g_file_test (path, G_FILE_TEST_EXISTS | G_FILE_TEST_IS_SYMLINK))
    return FALSE;
  if (g_key_file_load_from_file (key_file, path, G_KEY_FILE_NONE, NULL))
    *owner = g_key_file_get_string (key_file, group, root_key, NULL);
  return TRUE;
}

static gchar *
quote_exec (const gchar *argument)
{
  GString *quoted = g_string_new ("\"");
  for (const gchar *p = argument; *p; ++p)
    {
      if (*p == '"' || *p == '`' || *p == '$' || *p == '\\')
        g_string_append_c (quoted, '\\');
      if (*p == '%')
        g_string_append_c (quoted, '%');
      g_string_append_c (quoted, *p);
    }
  g_string_append_c (quoted, '"');
  return g_string_free_and_steal (quoted);
}

static GBytes *
create_entry (const gchar *root, gboolean shown)
{
  g_autoptr (GKeyFile) file = g_key_file_new ();
  g_autofree gchar *script = start_script (root);
  g_autofree gchar *exec = quote_exec (script);
  g_key_file_set_string (file, group, "Type", "Application");
  g_key_file_set_string (file, group, "Name", "MeshMC");
  g_key_file_set_string (file, group, "GenericName", "Minecraft launcher");
  g_key_file_set_string (file, group, "Comment", "Manage Minecraft instances with ease");
  g_key_file_set_string (file, group, "Exec", exec);
  g_key_file_set_string (file, group, "TryExec", script);
  g_key_file_set_string (file, group, "Icon", desktop_id);
  g_key_file_set_string (file, group, "StartupWMClass", "MeshMC");
  g_key_file_set_boolean (file, group, "StartupNotify", TRUE);
  g_key_file_set_boolean (file, group, "Terminal", FALSE);
  g_key_file_set_value (file, group, "Categories", "Game;");
  g_key_file_set_value (file, group, "Keywords", "game;Minecraft;");
  g_key_file_set_boolean (file, group, "NoDisplay", !shown);
  g_key_file_set_string (file, group, root_key, root);
  gsize length;
  gchar *contents = g_key_file_to_data (file, &length, NULL);
  return g_bytes_new_take (contents, length);
}

static gboolean
write_if_changed (const gchar *path, GBytes *content, GError **error)
{
  g_autoptr (GBytes) previous = mesh_fs_read (path, NULL);
  return (previous && g_bytes_equal (previous, content)) || mesh_fs_write (path, content, error);
}

static gboolean
write_entry (const gchar *path, const gchar *root, gboolean shown, const MeshMenuLocations *locations, GError **error)
{
  g_autoptr (GBytes) entry = create_entry (root, shown);
  if (!write_if_changed (path, entry, error))
    return FALSE;
  if (locations && locations->icon)
    {
      g_autofree gchar *icon = icon_path (locations);
      g_autoptr (GError) icon_error = NULL;
      if (!write_if_changed (icon, locations->icon, &icon_error))
        g_warning ("Cannot write the applications menu icon: %s", icon_error->message);
    }
  return TRUE;
}

MeshMenuStatus
mesh_desktop_menu_status (const gchar *root, const MeshMenuLocations *locations)
{
  g_autofree gchar *absolute = mesh_fs_absolute (root);
  MeshMenuStatus status = { .state = MESH_MENU_UNAVAILABLE, .why = unavailable (absolute, locations) };
  if (status.why)
    return status;
  if (packaged (locations))
    {
      status.state = MESH_MENU_PACKAGED;
      return status;
    }

  g_autofree gchar *path = entry_path (locations);
  g_autofree gchar *owner = NULL;
  if (!read_owner (path, &owner) || (owner && *owner && same_path (owner, absolute)))
    status.state = MESH_MENU_OURS;
  else
    {
      status.state = MESH_MENU_OTHER;
      status.other = g_steal_pointer (&owner);
    }
  return status;
}

gboolean
mesh_desktop_menu_update (const gchar *root, gboolean shown, const MeshMenuLocations *locations, GError **error)
{
  g_autofree gchar *absolute = mesh_fs_absolute (root);
  g_autofree gchar *reason = unavailable (absolute, locations);
  if (reason)
    return TRUE;

  g_autofree gchar *path = entry_path (locations);
  g_autofree gchar *owner = NULL;
  const gboolean exists = read_owner (path, &owner);
  if (packaged (locations))
    {
      if (!owner || !*owner)
        return TRUE;
      g_autofree gchar *icon = icon_path (locations);
      g_autoptr (GFile) entry_file = g_file_new_for_path (path);
      if (!g_file_delete (entry_file, NULL, error))
        return FALSE;
      g_unlink (icon);
      return TRUE;
    }

  if (exists && (!owner || !*owner))
    return TRUE;
  if (owner && !same_path (owner, absolute))
    {
      g_autofree gchar *script = start_script (owner);
      if (g_file_test (script, G_FILE_TEST_EXISTS))
        return TRUE;
    }
  return write_entry (path, absolute, shown, locations, error);
}

gboolean
mesh_desktop_menu_take_over (const gchar *root, gboolean shown, const MeshMenuLocations *locations, GError **error)
{
  g_autofree gchar *absolute = mesh_fs_absolute (root);
  g_autofree gchar *reason = unavailable (absolute, locations);
  if (reason || packaged (locations))
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_NOT_SUPPORTED,
                           reason ? reason : "A package provides the applications menu entry");
      return FALSE;
    }
  g_autofree gchar *path = entry_path (locations);
  return write_entry (path, absolute, shown, locations, error);
}
