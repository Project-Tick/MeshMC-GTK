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

#include "mesh-version-compare.h"

static const gchar *
numeric_prefix (const gchar *section)
{
  const gchar *cursor = section;
  while (*cursor && g_unichar_isdigit (g_utf8_get_char (cursor)))
    cursor = g_utf8_next_char (cursor);
  return cursor;
}

static gint
section_number (const gchar *section, const gchar *end)
{
  gint64 value;
  g_autofree gchar *prefix = g_strndup (section, end - section);
  if (!g_ascii_string_to_signed (prefix, 10, 0, G_MAXINT, &value, NULL))
    return 0;
  return (gint) value;
}

static gint
compare_sections (const gchar *left, const gchar *right)
{
  const gchar *left_suffix = numeric_prefix (left);
  const gchar *right_suffix = numeric_prefix (right);
  if (left_suffix == left || right_suffix == right)
    return g_strcmp0 (left, right);

  const gint a = section_number (left, left_suffix);
  const gint b = section_number (right, right_suffix);
  if (a != b)
    return a < b ? -1 : 1;
  return g_strcmp0 (left_suffix, right_suffix);
}

gint
mesh_version_compare (const gchar *left, const gchar *right)
{
  g_auto (GStrv) lhs = g_strsplit (left ? left : "", ".", -1);
  g_auto (GStrv) rhs = g_strsplit (right ? right : "", ".", -1);

  /* An explicitly empty version has one empty section. NULL is uninitialized. */
  const gchar *empty_section[] = { "", NULL };
  const gchar *const *a = left && !*left ? empty_section : (const gchar *const *) lhs;
  const gchar *const *b = right && !*right ? empty_section : (const gchar *const *) rhs;
  while (*a || *b)
    {
      const gint comparison = compare_sections (*a ? *a : "0", *b ? *b : "0");
      if (comparison)
        return comparison;
      if (*a)
        ++a;
      if (*b)
        ++b;
    }
  return 0;
}
