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
#include <glib.h>

G_BEGIN_DECLS
typedef enum
{
  MESH_LIST_HTML,
  MESH_LIST_MARKDOWN,
  MESH_LIST_TEXT,
  MESH_LIST_JSON,
  MESH_LIST_CSV,
  MESH_LIST_CUSTOM
} MeshListFormat;
typedef enum
{
  MESH_LIST_AUTHORS = 1 << 0,
  MESH_LIST_URL = 1 << 1,
  MESH_LIST_VERSION = 1 << 2,
  MESH_LIST_FILENAME = 1 << 3
} MeshListFields;
typedef struct
{
  const gchar *name;
  const gchar *version;
  const gchar *url;
  const gchar *filename;
  const gchar *mod_id;
  const gchar *const *authors;
} MeshContentListItem;
gchar *mesh_content_list_render (GPtrArray *items, MeshListFormat format, MeshListFields fields);
gchar *mesh_content_list_render_template (GPtrArray *items, const gchar *pattern);
const gchar *mesh_content_list_example (MeshListFormat format);
const gchar *mesh_content_list_extension (MeshListFormat format);
G_END_DECLS
