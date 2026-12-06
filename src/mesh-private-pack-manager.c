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

#include "mesh-private-pack-manager.h"
#include "mesh-file-system.h"

GHashTable *
mesh_ftb_private_codes_read (const gchar *path, GError **error)
{
  g_autoptr (GError) problem = NULL;
  g_autofree gchar *data = NULL;
  g_autoptr (GHashTable) codes = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, NULL);
  if (!g_file_get_contents (path, &data, NULL, &problem))
    {
      if (g_error_matches (problem, G_FILE_ERROR, G_FILE_ERROR_NOENT))
        return g_steal_pointer (&codes);
      g_propagate_error (error, g_steal_pointer (&problem));
      return NULL;
    }
  g_auto (GStrv) lines = g_strsplit (data, "\n", -1);
  for (guint i = 0; lines[i]; ++i)
    if (*g_strstrip (lines[i]))
      g_hash_table_add (codes, g_strdup (lines[i]));
  return g_steal_pointer (&codes);
}

gboolean
mesh_ftb_private_codes_write (const gchar *path, GHashTable *codes, GError **error)
{
  g_autoptr (GList) keys = g_hash_table_get_keys (codes);
  keys = g_list_sort (g_steal_pointer (&keys), (GCompareFunc) g_strcmp0);
  g_autoptr (GString) text = g_string_new (NULL);
  for (GList *link = keys; link; link = link->next)
    {
      const gchar *code = link->data;
      if (!*code || strpbrk (code, "\r\n"))
        {
          g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT, "Invalid private pack code");
          return FALSE;
        }
      if (text->len)
        g_string_append_c (text, '\n');
      g_string_append (text, code);
    }
  g_autoptr (GBytes) data = g_string_free_to_bytes (g_steal_pointer (&text));
  return mesh_fs_write (path, data, error);
}
