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

#include "mesh-ini-file.h"
#include "mesh-file-system.h"

GHashTable *
mesh_ini_new (void)
{
  return g_hash_table_new_full (g_str_hash, g_str_equal, g_free, g_free);
}

gchar *
mesh_ini_escape (const gchar *text)
{
  GString *escaped = g_string_new (NULL);
  for (const gchar *p = text; *p; ++p)
    {
      switch (*p)
        {
        case '\n':
          g_string_append (escaped, "\\n");
          break;
        case '\t':
          g_string_append (escaped, "\\t");
          break;
        case '\\':
          g_string_append (escaped, "\\\\");
          break;
        case '#':
          g_string_append (escaped, "\\#");
          break;
        default:
          g_string_append_c (escaped, *p);
          break;
        }
    }
  return g_string_free_and_steal (escaped);
}

gchar *
mesh_ini_unescape (const gchar *text)
{
  GString *plain = g_string_new (NULL);
  for (const gchar *p = text; *p; ++p)
    {
      if (*p == '\\')
        {
          ++p;
          if (!*p)
            break;
          g_string_append_c (plain, *p == 'n' ? '\n' : *p == 't' ? '\t'
                                                                 : *p);
        }
      else
        g_string_append_c (plain, *p);
    }
  return g_string_free_and_steal (plain);
}

static const gchar *
trim_unicode (gchar *text)
{
  const gchar *first = text;
  while (*first && g_unichar_isspace (g_utf8_get_char (first)))
    first = g_utf8_next_char (first);
  gchar *end = text + strlen (text);
  while (end > first)
    {
      gchar *previous = g_utf8_find_prev_char (first, end);
      if (!g_unichar_isspace (g_utf8_get_char (previous)))
        break;
      end = previous;
    }
  *end = 0;
  return first;
}

GHashTable *
mesh_ini_parse (GBytes *bytes, GError **error)
{
  gsize size;
  const gchar *data = g_bytes_get_data (bytes, &size);
  if (!size)
    return mesh_ini_new ();
  if (size > G_MAXSSIZE || !g_utf8_validate (data, size, NULL))
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "Settings file is not valid UTF-8");
      return NULL;
    }
  if (size >= 3 && memcmp (data, "\357\273\277", 3) == 0)
    {
      data += 3;
      size -= 3;
    }

  g_autofree gchar *text = g_strndup (data, size);
  g_auto (GStrv) lines = g_strsplit (text, "\n", -1);
  GHashTable *values = mesh_ini_new ();
  for (gchar **line = lines; *line; ++line)
    {
      gchar *p = *line;
      for (; *p; ++p)
        {
          if (*p == '\\' && p[1])
            ++p;
          else if (*p == '#')
            {
              *p = 0;
              break;
            }
        }
      gchar *equals = strchr (*line, '=');
      if (!equals)
        continue;
      *equals = 0;
      const gchar *key = trim_unicode (*line);
      const gchar *value = trim_unicode (equals + 1);
      g_hash_table_replace (values, g_strdup (key), mesh_ini_unescape (value));
    }
  return values;
}

GHashTable *
mesh_ini_read (const gchar *path, GError **error)
{
  g_autoptr (GBytes) bytes = mesh_fs_read (path, error);
  return bytes ? mesh_ini_parse (bytes, error) : NULL;
}

gboolean
mesh_ini_write (GHashTable *values, const gchar *path, GError **error)
{
  g_autoptr (GList) keys = g_list_sort (g_hash_table_get_keys (values), (GCompareFunc) g_strcmp0);
  g_autoptr (GString) document = g_string_new (NULL);
  for (const GList *key = keys; key; key = key->next)
    {
      g_autofree gchar *value = mesh_ini_escape (g_hash_table_lookup (values, key->data));
      g_string_append_printf (document, "%s=%s\n", (const gchar *) key->data, value);
    }
  g_autoptr (GBytes) bytes = g_bytes_new_static (document->str, document->len);
  return mesh_fs_write (path, bytes, error);
}
