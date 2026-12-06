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

#include "mesh-file-sink.h"

#include <errno.h>

#include <glib/gstdio.h>

#include "mesh-file-system.h"

struct _MeshNetSink
{
  GByteArray *memory;
  GOutputStream *stream;
  gchar *temporary;
  gchar *destination;
};

MeshNetSink *
mesh_net_sink_for_bytes (void)
{
  MeshNetSink *sink = g_new0 (MeshNetSink, 1);
  sink->memory = g_byte_array_new ();
  return sink;
}

MeshNetSink *
mesh_net_sink_for_file (const gchar *path, GError **error)
{
  if (!mesh_fs_ensure_parent (path, error))
    return NULL;
  g_autofree gchar *cookie = g_uuid_string_random ();
  g_autofree gchar *temporary = g_strconcat (path, ".", cookie, ".part", NULL);
  g_autoptr (GFile) file = g_file_new_for_path (temporary);
  GFileOutputStream *stream = g_file_create (file, G_FILE_CREATE_NONE, NULL, error);
  if (!stream)
    return NULL;

  MeshNetSink *sink = g_new0 (MeshNetSink, 1);
  sink->stream = G_OUTPUT_STREAM (stream);
  sink->destination = g_strdup (path);
  sink->temporary = g_steal_pointer (&temporary);
  return sink;
}

gboolean
mesh_net_file_has_data (const gchar *path)
{
  GStatBuf info;
  return path && g_stat (path, &info) == 0 && S_ISREG (info.st_mode) && info.st_size > 0;
}

gboolean
mesh_net_sink_write (MeshNetSink *sink, GBytes *chunk, GCancellable *cancellable, GError **error)
{
  gsize size;
  const guint8 *data = g_bytes_get_data (chunk, &size);
  if (sink->stream)
    return g_output_stream_write_all (sink->stream, data, size, NULL, cancellable, error);
  if (size > G_MAXUINT - sink->memory->len)
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_NO_SPACE, "Download is too large for memory");
      return FALSE;
    }
  g_byte_array_append (sink->memory, data, size);
  return TRUE;
}

gboolean
mesh_net_sink_commit (MeshNetSink *sink, GCancellable *cancellable, GBytes **body, GError **error)
{
  if (g_cancellable_set_error_if_cancelled (cancellable, error))
    return FALSE;
  if (sink->memory)
    {
      *body = g_byte_array_free_to_bytes (g_steal_pointer (&sink->memory));
      return TRUE;
    }
  if (!g_output_stream_close (sink->stream, cancellable, error) ||
      g_cancellable_set_error_if_cancelled (cancellable, error))
    return FALSE;
  if (g_rename (sink->temporary, sink->destination) != 0)
    {
      const gint code = errno;
      g_set_error (error, G_IO_ERROR, g_io_error_from_errno (code), "%s: %s", sink->destination, g_strerror (code));
      return FALSE;
    }
  g_clear_pointer (&sink->temporary, g_free);
  return TRUE;
}

void
mesh_net_sink_free (MeshNetSink *sink)
{
  if (!sink)
    return;
  g_clear_pointer (&sink->memory, g_byte_array_unref);
  g_clear_object (&sink->stream);
  if (sink->temporary)
    g_unlink (sink->temporary);
  g_free (sink->temporary);
  g_free (sink->destination);
  g_free (sink);
}
