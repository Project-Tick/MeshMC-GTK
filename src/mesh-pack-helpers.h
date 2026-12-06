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
#include <gio/gio.h>
G_BEGIN_DECLS
typedef enum
{
  MESH_FTB_PUBLIC,
  MESH_FTB_THIRD_PARTY,
  MESH_FTB_PRIVATE
} MeshFtbPackType;
typedef struct
{
  gchar *name;
  gchar *description;
  gchar *author;
  gchar **old_versions;
  gchar *version;
  gchar *minecraft;
  gchar *mods;
  gchar *logo;
  gchar *directory;
  gchar *file;
  gchar *code;
  gboolean broken;
  gboolean bugged;
  MeshFtbPackType type;
} MeshFtbPack;
void mesh_ftb_pack_free (MeshFtbPack *pack);
G_DEFINE_AUTOPTR_CLEANUP_FUNC (MeshFtbPack, mesh_ftb_pack_free)
G_END_DECLS
