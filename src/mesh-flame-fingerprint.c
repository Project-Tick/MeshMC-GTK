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

#include "mesh-flame-fingerprint.h"

#define MULTIPLIER 0x5bd1e995u

typedef struct
{
  guint32 hash;
  guint32 word;
  guint shift;
} Fingerprint;

static gboolean
ignored (guint8 byte)
{
  return byte == '\t' || byte == '\n' || byte == '\r' || byte == ' ';
}

static guint32
count (const guint8 *data, gsize length)
{
  guint32 size = 0;
  for (gsize i = 0; i < length; ++i)
    size += !ignored (data[i]);
  return size;
}

static void
consume (Fingerprint *hash, const guint8 *data, gsize length)
{
  for (gsize i = 0; i < length; ++i)
    {
      if (ignored (data[i]))
        continue;
      hash->word |= (guint32) data[i] << hash->shift;
      hash->shift += 8;
      if (hash->shift == 32)
        {
          guint32 part = hash->word * MULTIPLIER;
          part ^= part >> 24;
          hash->hash = (hash->hash * MULTIPLIER) ^ (part * MULTIPLIER);
          hash->word = 0;
          hash->shift = 0;
        }
    }
}

static guint32
finish (Fingerprint *state)
{
  guint32 hash = state->hash;
  if (state->shift)
    hash = (hash ^ state->word) * MULTIPLIER;
  hash ^= hash >> 13;
  hash *= MULTIPLIER;
  return hash ^ (hash >> 15);
}

guint32
mesh_flame_fingerprint_bytes (GBytes *bytes)
{
  gsize length;
  const guint8 *data = g_bytes_get_data (bytes, &length);
  Fingerprint hash = { .hash = 1 ^ count (data, length) };
  consume (&hash, data, length);
  return finish (&hash);
}

gboolean
mesh_flame_fingerprint_file (const gchar *path, guint32 *result, GCancellable *cancel, GError **error)
{
  g_autoptr (GFile) file = g_file_new_for_path (path);
  g_autoptr (GFileInputStream) stream = g_file_read (file, cancel, error);
  if (!stream)
    return FALSE;
  guint8 buffer[64 * 1024];
  guint32 length = 0;
  gssize read;
  while ((read = g_input_stream_read (G_INPUT_STREAM (stream), buffer, sizeof buffer, cancel, error)) > 0)
    length += count (buffer, read);
  if (read < 0 || !g_seekable_seek (G_SEEKABLE (stream), 0, G_SEEK_SET, cancel, error))
    return FALSE;
  Fingerprint hash = { .hash = 1 ^ length };
  while ((read = g_input_stream_read (G_INPUT_STREAM (stream), buffer, sizeof buffer, cancel, error)) > 0)
    consume (&hash, buffer, read);
  if (read < 0)
    return FALSE;
  *result = finish (&hash);
  return TRUE;
}
