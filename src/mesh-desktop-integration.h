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

#pragma once

#include <gio/gio.h>

G_BEGIN_DECLS

typedef enum
{
  MESH_MENU_UNSUPPORTED,
  MESH_MENU_UNAVAILABLE,
  MESH_MENU_PACKAGED,
  MESH_MENU_OURS,
  MESH_MENU_OTHER
} MeshMenuState;

typedef struct
{
  MeshMenuState state;
  gchar *why;
  gchar *other;
} MeshMenuStatus;

/* NULL locations use the user's XDG directories and the system defaults. */
typedef struct
{
  const gchar *data_home;
  const gchar *const *system_data_dirs;
  const gchar *temporary_directory;
  GBytes *icon;
} MeshMenuLocations;

const gchar *mesh_desktop_application_id (void);
MeshMenuStatus mesh_desktop_menu_status (const gchar *root, const MeshMenuLocations *locations);
void mesh_desktop_menu_status_clear (MeshMenuStatus *status);
gboolean mesh_desktop_menu_update (const gchar *root, gboolean shown, const MeshMenuLocations *locations, GError **error);
gboolean mesh_desktop_menu_take_over (const gchar *root, gboolean shown, const MeshMenuLocations *locations, GError **error);

G_DEFINE_AUTO_CLEANUP_CLEAR_FUNC (MeshMenuStatus, mesh_desktop_menu_status_clear)

G_END_DECLS
