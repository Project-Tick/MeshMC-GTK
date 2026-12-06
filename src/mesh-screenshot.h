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

#define MESH_TYPE_SCREENSHOT (mesh_screenshot_get_type ())
G_DECLARE_FINAL_TYPE (MeshScreenshot, mesh_screenshot, MESH, SCREENSHOT, GObject)

MeshScreenshot *mesh_screenshot_new (GFile *file);
GFile *mesh_screenshot_file (MeshScreenshot *shot);
const gchar *mesh_screenshot_imgur_id (MeshScreenshot *shot);
const gchar *mesh_screenshot_delete_hash (MeshScreenshot *shot);
const gchar *mesh_screenshot_url (MeshScreenshot *shot);
void mesh_screenshot_set_upload (MeshScreenshot *shot, const gchar *id, const gchar *delete_hash, const gchar *url);
