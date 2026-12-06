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
  MESH_CONTENT_MOD,
  MESH_CONTENT_RESOURCE_PACK,
  MESH_CONTENT_SHADER_PACK,
  MESH_CONTENT_DATA_PACK
} MeshContentType;

static inline gboolean
mesh_content_type_uses_loader (MeshContentType type)
{
  return type == MESH_CONTENT_MOD;
}

static inline const gchar *
mesh_content_type_id (MeshContentType type)
{
  static const gchar *const ids[] = { "mod", "resourcepack", "shader", "datapack" };
  return (guint) type < G_N_ELEMENTS (ids) ? ids[type] : ids[0];
}

static inline const gchar *
mesh_content_type_folder (MeshContentType type)
{
  static const gchar *const folders[] = { "mods", "resourcepacks", "shaderpacks", "datapacks" };
  return (guint) type < G_N_ELEMENTS (folders) ? folders[type] : folders[0];
}

static inline const gchar *
mesh_content_type_label (MeshContentType type)
{
  static const gchar *const labels[] = { "Mods", "Resource Packs", "Shader Packs", "Data Packs" };
  return (guint) type < G_N_ELEMENTS (labels) ? labels[type] : labels[0];
}

static inline const gchar *
mesh_content_type_noun (MeshContentType type, gboolean plural)
{
  static const gchar *const singular[] = { "mod", "resource pack", "shader pack", "data pack" };
  static const gchar *const nouns[] = { "mods", "resource packs", "shader packs", "data packs" };
  const guint index = (guint) type < G_N_ELEMENTS (singular) ? (guint) type : MESH_CONTENT_MOD;
  return plural ? nouns[index] : singular[index];
}

G_END_DECLS
