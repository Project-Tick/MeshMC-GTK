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

#pragma once

#include "mesh-content-type.h"

G_BEGIN_DECLS

typedef enum
{
  MESH_CONTENT_CURSEFORGE,
  MESH_CONTENT_MODRINTH
} MeshContentProvider;

typedef enum
{
  MESH_CONTENT_SIDE_ANY,
  MESH_CONTENT_SIDE_CLIENT,
  MESH_CONTENT_SIDE_SERVER,
  MESH_CONTENT_SIDE_UNIVERSAL
} MeshContentSide;

typedef struct
{
  const gchar *value;
  const gchar *label;
} MeshContentSort;

typedef struct
{
  const gchar *const *game_versions;
  const gchar *const *loaders;
  const gchar *const *category_ids;
  MeshContentSide side;
  gboolean open_source_only;
} MeshContentFilters;

typedef struct
{
  MeshContentType type;
  const gchar *term;
  MeshContentFilters filters;
  guint sort;
  guint offset;
} MeshContentSearch;

typedef struct
{
  MeshContentType type;
  const gchar *project_id;
  const gchar *const *game_versions;
  const gchar *const *loaders;
} MeshContentVersions;

static inline gboolean
mesh_content_has_values (const gchar *const *values)
{
  return values && values[0];
}

static inline void
mesh_content_append_query (GString *uri, const gchar *parameter, const gchar *value)
{
  g_autofree gchar *encoded = g_uri_escape_string (value ? value : "", NULL, FALSE);
  g_string_append_printf (uri, "%c%s=%s", strchr (uri->str, '?') ? '&' : '?', parameter, encoded);
}

G_END_DECLS
