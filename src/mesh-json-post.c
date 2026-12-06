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

#include "mesh-json-post.h"
#include "mesh-config.h"

typedef struct
{
  SoupMessage *message;
  MeshNetProgress progress;
  gpointer progress_data;
  guint64 written;
  gint64 length;
} PostRequest;

static void
post_request_free (gpointer data)
{
  PostRequest *request = data;
  g_clear_object (&request->message);
  g_free (request);
}

static void
on_wrote_data (SoupMessage *message, guint size, gpointer data)
{
  (void) message;
  PostRequest *request = data;
  request->written += size;
  request->progress (request->written, request->length, request->progress_data);
}

static void
post_done (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (GTask) task = data;
  PostRequest *request = g_task_get_task_data (task);
  g_autoptr (GError) error = NULL;
  g_autoptr (GBytes) response = soup_session_send_and_read_finish (SOUP_SESSION (source), result, &error);
  if (!response)
    {
      g_task_return_error (task, g_steal_pointer (&error));
      return;
    }
  const guint status = soup_message_get_status (request->message);
  if (status < 200 || status >= 300)
    {
      g_task_return_new_error (task, G_IO_ERROR, status == 404 ? G_IO_ERROR_NOT_FOUND : G_IO_ERROR_FAILED,
                               "HTTP %u: %s", status, soup_message_get_reason_phrase (request->message));
      return;
    }
  g_task_return_pointer (task, g_steal_pointer (&response), (GDestroyNotify) g_bytes_unref);
}

void
mesh_http_post_async (SoupSession *session, const MeshJsonPostOptions *options, const gchar *content_type, const gchar *authorization, GBytes *body, GCancellable *cancellable, MeshNetProgress progress, gpointer progress_data, GAsyncReadyCallback callback, gpointer data)
{
  g_autoptr (GTask) task = g_task_new (session, cancellable, callback, data);
  g_task_set_source_tag (task, mesh_http_post_async);
  if (g_task_return_error_if_cancelled (task))
    return;

  g_autoptr (SoupMessage) message = soup_message_new (SOUP_METHOD_POST, options->uri);
  if (!message)
    {
      g_task_return_new_error (task, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT, "Invalid POST URI");
      return;
    }

  SoupMessageHeaders *headers = soup_message_get_request_headers (message);
  soup_message_add_flags (message, SOUP_MESSAGE_NO_REDIRECT);
  soup_message_set_request_body_from_bytes (message, content_type, body);
  soup_message_headers_replace (headers, "Accept", "application/json");
  soup_message_headers_replace (headers, "Cache-Control", "no-store");
  if (options->user_agent)
    {
      g_autofree gchar *agent = g_strconcat (options->user_agent, " (Uncached)", NULL);
      soup_message_headers_replace (headers, "User-Agent", agent);
    }
  else
    soup_message_headers_replace (headers, "User-Agent", mesh_build_config.user_agent_uncached);
  GUri *uri = soup_message_get_uri (message);
  const gchar *host = g_uri_get_host (uri);
  if (host && g_strcmp0 (g_uri_get_scheme (uri), "https") == 0)
    {
      if (authorization)
        soup_message_headers_replace (headers, "Authorization", authorization);
      if (options->curseforge_key && *options->curseforge_key && g_ascii_strcasecmp (host, MESH_CURSEFORGE_API_HOST) == 0)
        soup_message_headers_replace (headers, "x-api-key", options->curseforge_key);
      if (options->paste_token && *options->paste_token && g_ascii_strcasecmp (host, "api.paste.ee") == 0)
        soup_message_headers_replace (headers, "X-Auth-Token", options->paste_token);
    }

  PostRequest *request = g_new0 (PostRequest, 1);
  request->message = g_steal_pointer (&message);
  request->progress = progress;
  request->progress_data = progress_data;
  request->length = g_bytes_get_size (body);
  if (progress)
    g_signal_connect (request->message, "wrote-body-data", G_CALLBACK (on_wrote_data), request);
  g_task_set_task_data (task, request, post_request_free);
  soup_session_send_and_read_async (session, request->message, G_PRIORITY_DEFAULT, cancellable,
                                    post_done, g_object_ref (task));
}

void
mesh_json_post_async (SoupSession *session, const MeshJsonPostOptions *options, GBytes *body, GCancellable *cancellable, MeshNetProgress progress, gpointer progress_data, GAsyncReadyCallback callback, gpointer data)
{
  mesh_http_post_async (session, options, "application/json", NULL, body, cancellable,
                        progress, progress_data, callback, data);
}

GBytes *
mesh_http_post_finish (SoupSession *session, GAsyncResult *result, guint *status, GError **error)
{
  g_return_val_if_fail (g_task_is_valid (result, session), NULL);
  if (status)
    {
      const PostRequest *request = g_task_get_task_data (G_TASK (result));
      *status = request ? soup_message_get_status (request->message) : 0;
    }
  return g_task_propagate_pointer (G_TASK (result), error);
}

GBytes *
mesh_json_post_finish (SoupSession *session, GAsyncResult *result, GError **error)
{
  return mesh_http_post_finish (session, result, NULL, error);
}
