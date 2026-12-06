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

#include "mesh-screenshot.h"
#include "mesh-strings.h"

struct _MeshScreenshot
{
  GObject parent;
  GFile *file;
  gchar *id;
  gchar *delete_hash;
  gchar *url;
};
G_DEFINE_TYPE (MeshScreenshot, mesh_screenshot, G_TYPE_OBJECT)
static void
mesh_screenshot_finalize (GObject *object)
{
  MeshScreenshot *shot = MESH_SCREENSHOT (object);
  g_object_unref (shot->file);
  g_free (shot->id);
  g_free (shot->delete_hash);
  g_free (shot->url);
  G_OBJECT_CLASS (mesh_screenshot_parent_class)->finalize (object);
}
static void
mesh_screenshot_class_init (MeshScreenshotClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = mesh_screenshot_finalize;
}
static void
mesh_screenshot_init (MeshScreenshot *shot)
{
  (void) shot;
}

MeshScreenshot *
mesh_screenshot_new (GFile *file)
{
  MeshScreenshot *shot = g_object_new (MESH_TYPE_SCREENSHOT, NULL);
  shot->file = g_object_ref (file);
  return shot;
}

GFile *
mesh_screenshot_file (MeshScreenshot *shot)
{
  return shot->file;
}
const gchar *
mesh_screenshot_imgur_id (MeshScreenshot *shot)
{
  return shot->id;
}
const gchar *
mesh_screenshot_delete_hash (MeshScreenshot *shot)
{
  return shot->delete_hash;
}
const gchar *
mesh_screenshot_url (MeshScreenshot *shot)
{
  return shot->url;
}
void
mesh_screenshot_set_upload (MeshScreenshot *shot, const gchar *id, const gchar *delete_hash, const gchar *url)
{
  mesh_strings_set (&shot->id, id);
  mesh_strings_set (&shot->delete_hash, delete_hash);
  mesh_strings_set (&shot->url, url);
}
