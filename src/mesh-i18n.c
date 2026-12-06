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

#include "mesh-i18n.h"

#include <locale.h>

void
mesh_i18n_init (const gchar *locale_dir)
{
  setlocale (LC_ALL, "");
#ifdef G_OS_WIN32
  g_autofree gunichar2 *wide_path = g_utf8_to_utf16 (locale_dir, -1, NULL, NULL, NULL);
  if (wide_path)
    wbindtextdomain (GETTEXT_PACKAGE, (const wchar_t *) wide_path);
#else
  bindtextdomain (GETTEXT_PACKAGE, locale_dir);
#endif
  bind_textdomain_codeset (GETTEXT_PACKAGE, "UTF-8");
  textdomain (GETTEXT_PACKAGE);
}

gchar *
mesh_format (const gchar *format, const gchar *const *arguments)
{
  const guint count = arguments ? g_strv_length ((gchar **) arguments) : 0;
  GString *result = g_string_new (NULL);
  for (const gchar *p = format; *p;)
    {
      if (*p == '%' && p[1] >= '1' && p[1] <= '9')
        {
          gchar *end;
          const guint64 index = g_ascii_strtoull (p + 1, &end, 10);
          if (index <= count)
            {
              g_string_append (result, arguments[index - 1]);
              p = end;
              continue;
            }
        }
      g_string_append_c (result, *p++);
    }
  return g_string_free_and_steal (result);
}
