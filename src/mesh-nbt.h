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

typedef enum
{
  NBT_END,
  NBT_BYTE,
  NBT_SHORT,
  NBT_INT,
  NBT_LONG,
  NBT_FLOAT,
  NBT_DOUBLE,
  NBT_BYTE_ARRAY,
  NBT_STRING,
  NBT_LIST,
  NBT_COMPOUND,
  NBT_INT_ARRAY,
  NBT_LONG_ARRAY
} NbtType;

typedef struct
{
  const guint8 *data;
  gsize size;
  gsize offset;
} NbtCursor;

typedef struct
{
  guint8 type;
  gsize start;
  gsize payload;
  gsize end;
} NbtTag;

NbtCursor mesh_nbt_cursor_for (GBytes *bytes);
gboolean mesh_nbt_root_compound (NbtCursor document, NbtTag *tag);
gboolean mesh_nbt_find_tag (NbtCursor document, const NbtTag *compound, const gchar *name, NbtTag *tag);
gboolean mesh_nbt_read_uint (NbtCursor *cursor, guint size, guint64 *number);
const guint8 *mesh_nbt_read_string (NbtCursor *cursor, guint64 *length);
gboolean mesh_nbt_read_integer (NbtCursor document, const NbtTag *compound, const gchar *name, gint64 *number);
gboolean mesh_nbt_skip_payload (NbtCursor *cursor, guint64 type, guint depth);
gchar *mesh_nbt_decode_name (const guint8 *text, gsize length);
gboolean mesh_nbt_write_string_tag (GByteArray *output, const gchar *key, const gchar *value, GError **error);
