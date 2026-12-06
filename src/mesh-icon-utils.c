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

#include "mesh-icon-utils.h"

#include <string.h>
#include <webp/decode.h>

#include "mesh-icon-engine.h"
#include "mesh-instance-icons.h"

static const gchar *extensions[] = { "svg", "png", "ico", "gif", "jpg", "jpeg" };

void
mesh_icon_resources_ensure (void)
{
  static gsize registered;
  if (g_once_init_enter (&registered))
    {
      mesh_instance_icons_register_resource ();
      g_once_init_leave (&registered, 1);
    }
}

gint
mesh_icon_extension_rank (const gchar *filename)
{
  const gchar *dot = strrchr (filename, '.');
  for (guint i = 0; dot && i < G_N_ELEMENTS (extensions); ++i)
    if (g_ascii_strcasecmp (dot + 1, extensions[i]) == 0)
      return i;
  return -1;
}

gchar *
mesh_icon_find_best (const gchar *folder, const gchar *key)
{
  g_autoptr (GDir) dir = g_dir_open (folder, 0, NULL);
  gchar *best = NULL;
  gint rank = G_N_ELEMENTS (extensions);
  const gchar *file;
  while (dir && (file = g_dir_read_name (dir)))
    {
      const gint next = mesh_icon_extension_rank (file);
      const gchar *dot = strrchr (file, '.');
      if (next < 0 || next > rank || (gsize) (dot - file) != strlen (key) || strncmp (file, key, dot - file))
        continue;
      g_autofree gchar *path = g_build_filename (folder, file, NULL);
      if (g_file_test (path, G_FILE_TEST_IS_REGULAR) && (next < rank || g_strcmp0 (path, best) < 0))
        {
          g_free (best);
          best = g_steal_pointer (&path);
          rank = next;
        }
    }
  return best;
}

GtkFileFilter *
mesh_icon_file_filter (void)
{
  GtkFileFilter *filter = gtk_file_filter_new ();
  gtk_file_filter_set_name (filter, "Image files");
  for (guint i = 0; i < G_N_ELEMENTS (extensions); ++i)
    gtk_file_filter_add_suffix (filter, extensions[i]);
  return filter;
}

GdkPaintable *
mesh_icon_from_file (const gchar *path)
{
  MeshFileIcon *icon = mesh_file_icon_new (path);
  return icon ? GDK_PAINTABLE (icon) : NULL;
}

GdkTexture *
mesh_icon_texture_from_bytes (GBytes *bytes, GError **error)
{
  gsize size;
  const guint8 *data = g_bytes_get_data (bytes, &size);
  if (size < 12 || memcmp (data, "RIFF", 4) || memcmp (data + 8, "WEBP", 4))
    return gdk_texture_new_from_bytes (bytes, error);

  gint width, height;
  if (!WebPGetInfo (data, size, &width, &height) || width > 4096 || height > 4096)
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "Invalid WebP icon dimensions");
      return NULL;
    }
  const gint stride = width * 4;
  const gsize length = (gsize) stride * height;
  g_autofree guint8 *pixels = g_malloc (length);
  if (!WebPDecodeRGBAInto (data, size, pixels, length, stride))
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "Could not decode WebP icon");
      return NULL;
    }
  g_autoptr (GBytes) rgba = g_bytes_new_take (g_steal_pointer (&pixels), length);
  return gdk_memory_texture_new (width, height, GDK_MEMORY_R8G8B8A8, rgba, stride);
}

gboolean
mesh_icon_save_square (GdkPaintable *icon, const gchar *path, const gchar *format, GError **error)
{
  g_autoptr (GdkPixbuf) pixels = NULL;
  if (MESH_IS_FILE_ICON (icon))
    pixels = mesh_file_icon_pixels (MESH_FILE_ICON (icon), 128, 128);
  else if (GDK_IS_TEXTURE (icon))
    pixels = mesh_icon_texture_pixels (GDK_TEXTURE (icon));
  else if (GTK_IS_ICON_PAINTABLE (icon))
    {
      GFile *file = gtk_icon_paintable_get_file (GTK_ICON_PAINTABLE (icon));
      g_autoptr (GFileInputStream) stream = file ? g_file_read (file, NULL, error) : NULL;
      if (file && !stream)
        return FALSE;
      if (stream)
        {
          pixels = gdk_pixbuf_new_from_stream_at_scale (G_INPUT_STREAM (stream), 512, 512, TRUE, NULL, error);
          if (!pixels)
            return FALSE;
        }
    }
  if (!pixels)
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "No icon image to export");
      return FALSE;
    }
  g_autoptr (GdkPixbuf) fitted = mesh_icon_fit_pixels (pixels, 128, 128);
  g_autoptr (GdkPixbuf) square = gdk_pixbuf_new (GDK_COLORSPACE_RGB, TRUE, 8, 128, 128);
  gdk_pixbuf_fill (square, 0);
  const gint w = gdk_pixbuf_get_width (fitted), h = gdk_pixbuf_get_height (fitted);
  gdk_pixbuf_copy_area (fitted, 0, 0, w, h, square, (128 - w) / 2, (128 - h) / 2);
  return gdk_pixbuf_save (square, path, format ? format : "png", error, NULL);
}
