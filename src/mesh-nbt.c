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

#include "mesh-nbt.h"

static const guint8 *
take (NbtCursor *cursor, gsize count)
{
  if (count > cursor->size - cursor->offset)
    return NULL;
  const guint8 *start = cursor->data + cursor->offset;
  cursor->offset += count;
  return start;
}

gboolean
mesh_nbt_read_uint (NbtCursor *cursor, guint size, guint64 *number)
{
  const guint8 *data = take (cursor, size);
  if (!data)
    return FALSE;
  *number = 0;
  for (guint i = 0; i < size; ++i)
    *number = (*number << 8) | data[i];
  return TRUE;
}

const guint8 *
mesh_nbt_read_string (NbtCursor *cursor, guint64 *length)
{
  return mesh_nbt_read_uint (cursor, 2, length) ? take (cursor, *length) : NULL;
}

gboolean mesh_nbt_skip_payload (NbtCursor *cursor, guint64 type, guint depth);

static gboolean
skip_compound (NbtCursor *cursor, guint depth)
{
  guint64 type, length;
  while (mesh_nbt_read_uint (cursor, 1, &type))
    {
      if (type == NBT_END)
        return TRUE;
      if (!mesh_nbt_read_string (cursor, &length) || !mesh_nbt_skip_payload (cursor, type, depth + 1))
        return FALSE;
    }
  return FALSE;
}

gboolean
mesh_nbt_skip_payload (NbtCursor *cursor, guint64 type, guint depth)
{
  static const guint sizes[] = { 0, 1, 2, 4, 8, 4, 8 };
  if (depth > 64)
    return FALSE;
  if (type > NBT_END && type < G_N_ELEMENTS (sizes))
    return take (cursor, sizes[type]) != NULL;
  guint64 count, item;
  switch (type)
    {
    case NBT_BYTE_ARRAY:
    case NBT_INT_ARRAY:
    case NBT_LONG_ARRAY:
      item = type == NBT_BYTE_ARRAY ? 1 : type == NBT_INT_ARRAY ? 4
                                                                : 8;
      return mesh_nbt_read_uint (cursor, 4, &count) &&
             count <= (cursor->size - cursor->offset) / item &&
             take (cursor, count * item) != NULL;
    case NBT_STRING:
      return mesh_nbt_read_string (cursor, &count) != NULL;
    case NBT_LIST:
      if (!mesh_nbt_read_uint (cursor, 1, &item) || !mesh_nbt_read_uint (cursor, 4, &count) ||
          item > NBT_LONG_ARRAY || (item == NBT_END && count > 0) ||
          count > cursor->size - cursor->offset)
        return FALSE;
      while (count--)
        if (!mesh_nbt_skip_payload (cursor, item, depth + 1))
          return FALSE;
      return TRUE;
    case NBT_COMPOUND:
      return skip_compound (cursor, depth);
    default:
      return FALSE;
    }
}

gboolean
mesh_nbt_find_tag (NbtCursor document, const NbtTag *compound, const gchar *name, NbtTag *tag)
{
  if (compound->type != NBT_COMPOUND)
    return FALSE;
  document.offset = compound->payload;
  document.size = compound->end;
  guint64 type, length;
  const gsize name_length = strlen (name);
  while (document.offset < document.size)
    {
      const gsize start = document.offset;
      if (!mesh_nbt_read_uint (&document, 1, &type) || type == NBT_END)
        return FALSE;
      const guint8 *text = mesh_nbt_read_string (&document, &length);
      const gsize payload = document.offset;
      if (!text || !mesh_nbt_skip_payload (&document, type, 0))
        return FALSE;
      if (length == name_length && memcmp (text, name, length) == 0)
        {
          *tag = (NbtTag){ type, start, payload, document.offset };
          return TRUE;
        }
    }
  return FALSE;
}

NbtCursor
mesh_nbt_cursor_for (GBytes *bytes)
{
  NbtCursor cursor = { 0 };
  cursor.data = g_bytes_get_data (bytes, &cursor.size);
  return cursor;
}

gboolean
mesh_nbt_root_compound (NbtCursor document, NbtTag *tag)
{
  guint64 type, length;
  if (!mesh_nbt_read_uint (&document, 1, &type) || type != NBT_COMPOUND ||
      !mesh_nbt_read_string (&document, &length) || length != 0)
    return FALSE;
  const gsize payload = document.offset;
  if (!skip_compound (&document, 0))
    return FALSE;
  *tag = (NbtTag){ NBT_COMPOUND, 0, payload, document.offset };
  return TRUE;
}

gboolean
mesh_nbt_read_integer (NbtCursor document, const NbtTag *compound, const gchar *name, gint64 *number)
{
  NbtTag tag;
  if (!mesh_nbt_find_tag (document, compound, name, &tag) || (tag.type != NBT_LONG && tag.type != NBT_INT))
    return FALSE;
  guint64 bits;
  document.offset = tag.payload;
  if (!mesh_nbt_read_uint (&document, tag.type == NBT_LONG ? 8 : 4, &bits))
    return FALSE;
  *number = tag.type == NBT_LONG ? (gint64) bits : (gint32) bits;
  return TRUE;
}

gchar *
mesh_nbt_decode_name (const guint8 *text, gsize length)
{
  if (g_utf8_validate ((const gchar *) text, length, NULL))
    return g_strndup ((const gchar *) text, length);
  /* Java's modified UTF-8 stores supplementary characters as UTF-16 surrogate pairs. */
  g_autofree gunichar2 *units = g_new (gunichar2, length);
  gsize total = 0;
  for (gsize i = 0; i < length;)
    {
      guint8 start = text[i++];
      guint remaining = start < 0x80 ? 0 : (start & 0xe0) == 0xc0 ? 1
                                       : (start & 0xf0) == 0xe0   ? 2
                                                                  : 3;
      if (remaining == 3 || remaining > length - i)
        break;
      guint value = start & (remaining == 0 ? 0x7f : remaining == 1 ? 0x1f
                                                                    : 0x0f);
      while (remaining && (text[i] & 0xc0) == 0x80)
        {
          value = (value << 6) | (text[i++] & 0x3f);
          --remaining;
        }
      if (remaining != 0)
        break;
      units[total++] = value ? value : 0xfffd;
      if (i == length)
        {
          gchar *decoded = g_utf16_to_utf8 (units, total, NULL, NULL, NULL);
          if (decoded)
            return decoded;
        }
    }
  return g_utf8_make_valid ((const gchar *) text, length);
}

gboolean
mesh_nbt_write_string_tag (GByteArray *output, const gchar *key, const gchar *value, GError **error)
{
  g_autofree gunichar2 *units = g_utf8_to_utf16 (value, -1, NULL, NULL, error);
  if (!units)
    return FALSE;

  g_autoptr (GByteArray) payload = g_byte_array_new ();
  for (guint i = 0; units[i]; ++i)
    {
      guint value = units[i];
      if (value < 0x80)
        {
          const guint8 c = value;
          g_byte_array_append (payload, &c, 1);
        }
      else if (value < 0x800)
        {
          const guint8 encoded[] = { 0xc0 | (value >> 6), 0x80 | (value & 0x3f) };
          g_byte_array_append (payload, encoded, sizeof encoded);
        }
      else
        {
          const guint8 encoded[] = { 0xe0 | (value >> 12), 0x80 | ((value >> 6) & 0x3f), 0x80 | (value & 0x3f) };
          g_byte_array_append (payload, encoded, sizeof encoded);
        }
      if (payload->len > G_MAXUINT16)
        {
          g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT, "The Minecraft data string is too long");
          return FALSE;
        }
    }
  gsize key_length = strlen (key);
  if (key_length > G_MAXUINT16)
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT, "The Minecraft data key is too long");
      return FALSE;
    }
  const guint8 header[] = { NBT_STRING, key_length >> 8, key_length & 0xff };
  const guint8 length[] = { payload->len >> 8, payload->len & 0xff };
  g_byte_array_append (output, header, sizeof header);
  g_byte_array_append (output, (const guint8 *) key, key_length);
  g_byte_array_append (output, length, sizeof length);
  g_byte_array_append (output, payload->data, payload->len);
  return TRUE;
}
