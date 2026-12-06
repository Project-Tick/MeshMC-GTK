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

#include "mesh-imgur-album-creation.h"

GBytes *
mesh_imgur_album_form (GPtrArray *shots, GError **error)
{
  if (!shots || !shots->len)
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT, "An album needs at least one uploaded screenshot");
      return NULL;
    }
  g_autoptr (GString) form = g_string_new ("deletehashes=");
  for (guint i = 0; i < shots->len; ++i)
    {
      const gchar *key = mesh_screenshot_delete_hash (shots->pdata[i]);
      if (!key || !*key)
        {
          g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT, "A screenshot is missing its Imgur deletion key");
          return NULL;
        }
      g_autofree gchar *escaped = g_uri_escape_string (key, NULL, FALSE);
      if (i)
        g_string_append_c (form, ',');
      g_string_append (form, escaped);
    }
  g_string_append (form, "&title=Minecraft%20Screenshots&privacy=hidden");
  return g_string_free_to_bytes (g_steal_pointer (&form));
}

MeshImgurAction *
mesh_imgur_album_new (SoupSession *session, const MeshImgurOptions *options, GPtrArray *shots)
{
  return mesh_imgur_action_new_album (session, options, shots);
}
