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

#include "mesh-desktop-integration.h"

const gchar *
mesh_desktop_application_id (void)
{
  return "org.gnome.gitlab.msduman.MeshMC";
}

MeshMenuStatus
mesh_desktop_menu_status (const gchar *root, const MeshMenuLocations *locations)
{
  (void) root;
  (void) locations;
  return (MeshMenuStatus){ .state = MESH_MENU_UNSUPPORTED };
}

void
mesh_desktop_menu_status_clear (MeshMenuStatus *status)
{
  g_clear_pointer (&status->why, g_free);
  g_clear_pointer (&status->other, g_free);
}

gboolean
mesh_desktop_menu_update (const gchar *root, gboolean shown, const MeshMenuLocations *locations, GError **error)
{
  (void) root;
  (void) shown;
  (void) locations;
  (void) error;
  return TRUE;
}

gboolean
mesh_desktop_menu_take_over (const gchar *root, gboolean shown, const MeshMenuLocations *locations, GError **error)
{
  (void) root;
  (void) shown;
  (void) locations;
  g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_NOT_SUPPORTED, "Applications menu installation is unsupported");
  return FALSE;
}
