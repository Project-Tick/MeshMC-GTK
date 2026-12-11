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

#include "mesh-skin-utils.h"

#include <string.h>

#include "mesh-skin-assets.h"

GBytes *
mesh_skin_resource (const gchar *group, const gchar *file, GError **error)
{
  static gsize initialized;
  if (g_once_init_enter (&initialized))
    {
      mesh_skin_assets_register_resource ();
      g_once_init_leave (&initialized, 1);
    }
  g_autofree gchar *path = g_strconcat ("/org/gnome/gitlab/msduman/MeshMC/skins/", group, "/", file, NULL);
  return g_resources_lookup_data (path, G_RESOURCE_LOOKUP_FLAGS_NONE, error);
}

GdkPixbuf *
mesh_skin_placeholder (const gchar *filename)
{
  g_autoptr (GBytes) bytes = mesh_skin_resource ("textures", filename, NULL);
  if (!bytes)
    return NULL;
  g_autoptr (GInputStream) stream = g_memory_input_stream_new_from_bytes (bytes);
  return gdk_pixbuf_new_from_stream (stream, NULL, NULL);
}

static guint32
big_endian (const guint8 *data)
{
  guint32 value;
  memcpy (&value, data, sizeof (value));
  return GUINT32_FROM_BE (value);
}

static gboolean
valid_png (GBytes *bytes, gboolean cape)
{
  gsize size;
  const guint8 *data = g_bytes_get_data (bytes, &size);
  if (size < 33 || size > (cape ? MESH_CAPE_MAX_BYTES : MESH_SKIN_MAX_BYTES) ||
      memcmp (data, "\x89PNG\r\n\x1a\n", 8) || memcmp (data + 12, "IHDR", 4) || big_endian (data + 8) != 13)
    return FALSE;
  const guint width = big_endian (data + 16), height = big_endian (data + 20);
  if (cape)
    return height >= 17 && height <= 128 && width >= (height >= 34 ? 44 : 22) && width <= 256;
  return width == 64 && (height == 32 || height == 64);
}

static GdkPixbuf *
decode_png (GBytes *bytes, gboolean cape, GError **error)
{
  if (!valid_png (bytes, cape))
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "Invalid PNG format or texture dimensions");
      return NULL;
    }
  g_autoptr (GInputStream) stream = g_memory_input_stream_new_from_bytes (bytes);
  g_autoptr (GdkPixbuf) decoded = gdk_pixbuf_new_from_stream (stream, NULL, error);
  if (!decoded)
    return NULL;
  if (gdk_pixbuf_get_has_alpha (decoded))
    return g_steal_pointer (&decoded);
  return gdk_pixbuf_add_alpha (decoded, FALSE, 0, 0, 0);
}

GdkPixbuf *
mesh_cape_decode (GBytes *bytes, GError **error)
{
  return decode_png (bytes, TRUE, error);
}

GdkPixbuf *
mesh_skin_decode (GBytes *bytes, GError **error)
{
  GdkPixbuf *decoded = decode_png (bytes, FALSE, error);
  if (!decoded)
    return NULL;
  guint8 *pixels = gdk_pixbuf_get_pixels (decoded);
  const gint stride = gdk_pixbuf_get_rowstride (decoded);
  const gint height = gdk_pixbuf_get_height (decoded);
  gboolean opaque = TRUE;
  for (gint y = 0; y < height && opaque; ++y)
    for (gint x = 0; x < 64; ++x)
      if (pixels[y * stride + x * 4 + 3] != 255)
        {
          opaque = FALSE;
          break;
        }
  if (opaque)
    {
      guint8 mask[4];
      memcpy (mask, pixels, sizeof (mask));
      for (gint y = 0; y < height; ++y)
        for (gint x = 0; x < 64; ++x)
          {
            guint8 *pixel = pixels + y * stride + x * 4;
            /* Retain the existing colour-key handling for old opaque skins. */
            pixel[3] = !memcmp (pixel, mask, 4) ? 0 : 255;
          }
    }
  return decoded;
}

gchar *
mesh_skin_hash (GdkPixbuf *image)
{
  g_autoptr (GChecksum) sum = g_checksum_new (G_CHECKSUM_SHA256);
  const gint width = gdk_pixbuf_get_width (image), height = gdk_pixbuf_get_height (image);
  const gint stride = gdk_pixbuf_get_rowstride (image), channels = gdk_pixbuf_get_n_channels (image);
  const guchar *pixels = gdk_pixbuf_read_pixels (image);
  for (gint x = 0; x < width; ++x)
    for (gint y = 0; y < height; ++y)
      {
        const guint8 *src = pixels + y * stride + x * channels;
        guint8 color[4] = { src[0], src[1], src[2], channels == 4 ? src[3] : 255 };
        if (!color[3])
          memset (color, 0, sizeof (color));
        g_checksum_update (sum, color, sizeof (color));
      }
  return g_strdup (g_checksum_get_string (sum));
}
