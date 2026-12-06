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

#include "mesh-strings.h"

gboolean
mesh_strings_set (gchar **target, const gchar *text)
{
  if (g_strcmp0 (*target, text) == 0)
    return FALSE;
  gchar *copy = g_strdup (text);
  g_free (*target);
  *target = copy;
  return TRUE;
}

static const gchar *
skip_spaces (const gchar *value)
{
  while (*value && g_unichar_isspace (g_utf8_get_char (value)))
    value = g_utf8_next_char (value);
  return value;
}

static const gchar *
skip_zeroes (const gchar *value)
{
  while (*value && g_unichar_digit_value (g_utf8_get_char (value)) == 0)
    value = g_utf8_next_char (value);
  return value;
}

static gint
compare_digits (const gchar *left, const gchar *right)
{
  gint order = 0;
  while (g_unichar_isdigit (g_utf8_get_char (left)) && g_unichar_isdigit (g_utf8_get_char (right)))
    {
      const gunichar a = g_utf8_get_char (left);
      const gunichar b = g_utf8_get_char (right);
      if (!order && a != b)
        order = a < b ? -1 : 1;
      left = g_utf8_next_char (left);
      right = g_utf8_next_char (right);
    }
  if (g_unichar_isdigit (g_utf8_get_char (left)))
    return 1;
  if (g_unichar_isdigit (g_utf8_get_char (right)))
    return -1;
  return order;
}

gint
mesh_strings_natural_compare (const gchar *left, const gchar *right, gboolean case_sensitive)
{
  const gchar *a = left;
  const gchar *b = right;
  for (;;)
    {
      a = skip_spaces (a);
      b = skip_spaces (b);
      gunichar ac = g_utf8_get_char (a);
      gunichar bc = g_utf8_get_char (b);
      if (g_unichar_isdigit (ac) && g_unichar_isdigit (bc))
        {
          a = skip_zeroes (a);
          b = skip_zeroes (b);
          const gint numeric_order = compare_digits (a, b);
          if (numeric_order)
            return numeric_order;
          ac = g_utf8_get_char (a);
          bc = g_utf8_get_char (b);
        }

      gchar ac_utf8[7] = { 0 };
      gchar bc_utf8[7] = { 0 };
      g_unichar_to_utf8 (case_sensitive ? ac : g_unichar_tolower (ac), ac_utf8);
      g_unichar_to_utf8 (case_sensitive ? bc : g_unichar_tolower (bc), bc_utf8);
      const gint order = g_utf8_collate (ac_utf8, bc_utf8);
      if (order)
        return order;
      if (!*a || !*b)
        break;
      a = g_utf8_next_char (a);
      b = g_utf8_next_char (b);
    }
  if (case_sensitive)
    return g_strcmp0 (left, right);
  g_autofree gchar *folded_left = g_utf8_casefold (left, -1);
  g_autofree gchar *folded_right = g_utf8_casefold (right, -1);
  return g_strcmp0 (folded_left, folded_right);
}
