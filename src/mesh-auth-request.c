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

#include "mesh-auth-request.h"

#define AUTH_BODY_LIMIT (4 * 1024 * 1024)

typedef struct
{
  SoupMessage *message;
  GInputStream *stream;
  GByteArray *bytes;
  GCancellable *parent;
  GCancellable *local;
  GSource *timeout;
  gulong handler;
  gboolean timed_out;
} AuthRequest;

void
mesh_auth_reply_free (MeshAuthReply *reply)
{
  g_bytes_unref (reply->body);
  g_free (reply);
}

static void
request_free (gpointer data)
{
  AuthRequest *request = data;
  if (request->timeout)
    {
      g_source_destroy (request->timeout);
      g_source_unref (request->timeout);
    }
  if (request->handler)
    g_cancellable_disconnect (request->parent, request->handler);
  g_clear_object (&request->parent);
  g_clear_object (&request->local);
  g_clear_object (&request->message);
  g_clear_object (&request->stream);
  g_clear_pointer (&request->bytes, g_byte_array_unref);
  g_free (request);
}

static gboolean
expired (gpointer data)
{
  AuthRequest *request = data;
  request->timed_out = TRUE;
  g_cancellable_cancel (request->local);
  return G_SOURCE_REMOVE;
}

static void
cancel (GCancellable *parent, gpointer data)
{
  (void) parent;
  g_cancellable_cancel (data);
}

static void
return_error (GTask *task, GError *error)
{
  AuthRequest *request = g_task_get_task_data (task);
  if (request->timed_out)
    {
      g_error_free (error);
      g_task_return_new_error (task, G_IO_ERROR, G_IO_ERROR_TIMED_OUT, "Authentication request timed out");
    }
  else
    g_task_return_error (task, error);
}

static void
read_more (GTask *task);

static void
chunk_read (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (GTask) task = data;
  AuthRequest *request = g_task_get_task_data (task);
  g_autoptr (GError) error = NULL;
  g_autoptr (GBytes) bytes = g_input_stream_read_bytes_finish (G_INPUT_STREAM (source), result, &error);
  if (!bytes)
    {
      return_error (task, g_steal_pointer (&error));
      return;
    }
  gsize length;
  const guint8 *chunk = g_bytes_get_data (bytes, &length);
  if (!length)
    {
      g_source_destroy (request->timeout);
      MeshAuthReply *reply = g_new (MeshAuthReply, 1);
      *reply = (MeshAuthReply){ soup_message_get_status (request->message),
                                g_byte_array_free_to_bytes (g_steal_pointer (&request->bytes)) };
      g_task_return_pointer (task, reply, (GDestroyNotify) mesh_auth_reply_free);
      return;
    }
  if (length > AUTH_BODY_LIMIT - request->bytes->len)
    {
      g_task_return_new_error (task, G_IO_ERROR, G_IO_ERROR_NO_SPACE, "Authentication response exceeds the size limit");
      return;
    }
  g_byte_array_append (request->bytes, chunk, length);
  read_more (task);
}

static void
read_more (GTask *task)
{
  AuthRequest *request = g_task_get_task_data (task);
  g_input_stream_read_bytes_async (request->stream, 16 * 1024, G_PRIORITY_DEFAULT, request->local, chunk_read, g_object_ref (task));
}

static void
headers_read (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (GTask) task = data;
  AuthRequest *request = g_task_get_task_data (task);
  g_autoptr (GError) error = NULL;
  request->stream = soup_session_send_finish (SOUP_SESSION (source), result, &error);
  if (request->stream)
    read_more (task);
  else
    return_error (task, g_steal_pointer (&error));
}

void
mesh_auth_request_async (SoupSession *session, SoupMessage *message, GCancellable *cancellable, GAsyncReadyCallback callback, gpointer data)
{
  g_autoptr (GTask) task = g_task_new (session, cancellable, callback, data);
  g_task_set_source_tag (task, mesh_auth_request_async);
  AuthRequest *request = g_new0 (AuthRequest, 1);
  request->message = g_object_ref (message);
  request->bytes = g_byte_array_new ();
  request->local = g_cancellable_new ();
  if (cancellable)
    {
      request->parent = g_object_ref (cancellable);
      request->handler = g_cancellable_connect (cancellable, G_CALLBACK (cancel), request->local, NULL);
    }
  request->timeout = g_timeout_source_new_seconds (60);
  g_source_set_callback (request->timeout, expired, request, NULL);
  g_source_attach (request->timeout, g_task_get_context (task));
  g_task_set_task_data (task, request, request_free);
  soup_message_add_flags (message, SOUP_MESSAGE_NO_REDIRECT);
  soup_session_send_async (session, message, G_PRIORITY_DEFAULT, request->local, headers_read, g_object_ref (task));
}

MeshAuthReply *
mesh_auth_request_finish (SoupSession *session, GAsyncResult *result, GError **error)
{
  g_return_val_if_fail (g_task_is_valid (result, session), NULL);
  return g_task_propagate_pointer (G_TASK (result), error);
}
