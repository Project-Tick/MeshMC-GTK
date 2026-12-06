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

#include "mesh-filter.h"

typedef enum
{
  FILTER_CONTAINS,
  FILTER_EXACT,
  FILTER_REGEX
} MeshFilterKind;

struct _MeshFilter
{
  MeshFilterKind kind;
  gchar *pattern;
  GRegex *regex;
  gboolean invert;
};

MeshFilter *
mesh_filter_new_contains (const gchar *needle)
{
  MeshFilter *filter = g_new0 (MeshFilter, 1);
  filter->kind = FILTER_CONTAINS;
  filter->pattern = g_strdup (needle);
  return filter;
}

MeshFilter *
mesh_filter_new_exact (const gchar *pattern)
{
  MeshFilter *filter = g_new0 (MeshFilter, 1);
  filter->kind = FILTER_EXACT;
  filter->pattern = g_strdup (pattern);
  return filter;
}

MeshFilter *
mesh_filter_new_regex (const gchar *pattern, gboolean invert, GError **error)
{
  g_autoptr (GRegex) regex = g_regex_new (pattern, G_REGEX_OPTIMIZE, 0, error);
  if (!regex)
    return NULL;
  MeshFilter *filter = g_new0 (MeshFilter, 1);
  filter->kind = FILTER_REGEX;
  filter->regex = g_steal_pointer (&regex);
  filter->invert = !!invert;
  return filter;
}

gboolean
mesh_filter_accepts (const MeshFilter *filter, const gchar *value)
{
  switch (filter->kind)
    {
    case FILTER_CONTAINS:
      return g_strstr_len (value, -1, filter->pattern) != NULL;
    case FILTER_EXACT:
      return g_strcmp0 (value, filter->pattern) == 0;
    case FILTER_REGEX:
      return g_regex_match (filter->regex, value, 0, NULL) != filter->invert;
    }
  g_assert_not_reached ();
}

void
mesh_filter_free (MeshFilter *filter)
{
  if (!filter)
    return;
  g_free (filter->pattern);
  g_clear_pointer (&filter->regex, g_regex_unref);
  g_free (filter);
}
