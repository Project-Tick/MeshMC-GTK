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

#include "mesh-download.h"
#include "mesh-config.h"

#include "mesh-checksum-validator.h"
#include "mesh-file-system.h"
#include "mesh-meta-cache-sink.h"
#include "mesh-size-validator.h"

enum
{
  CONNECT_TIMEOUT_MS = 5000,
  READ_CHUNK_SIZE = 64 * 1024,
  MAX_REDIRECTS = 10
};

typedef struct
{
  MeshNetAction parent;
  SoupSession *session;
  gchar *uri;
  gchar *destination;
  gchar *user_agent;
  gchar *curseforge_key;
  gchar **explicit_mirrors;
  MeshMirrors *mirrors;
  MeshHttpCache *cache;
  MeshCacheEntry *entry;
  MeshNetValidation validation;
  gchar *digest;
  MeshDownloadFlags flags;
  guint stall_timeout_ms;
  gboolean (*validate_body) (GBytes *bytes, gpointer data, GError **error);
  gpointer validation_data;
} MeshDownload;

typedef MeshNetActionClass MeshDownloadClass;
G_DEFINE_TYPE (MeshDownload, mesh_download, MESH_TYPE_NET_ACTION)

typedef struct
{
  gchar **candidates;
  guint attempt;
  gchar *uri;
  guint redirects;
  guint status;
  gboolean saw_not_found;
  gboolean timed_out;
  gboolean conditional;
  gboolean retry_without_cache;
  guint64 received;
  gint64 content_length;
  GCancellable *outer;
  GCancellable *request;
  gulong cancel_handler;
  GSource *timer;
  SoupMessage *message;
  GInputStream *stream;
  MeshNetSink *sink;
  GChecksum *checksum;
  GChecksum *md5;
  GByteArray *body_to_validate;
  MeshNetProgress progress;
  gpointer progress_data;
} DownloadTransfer;

static void
stop_timer (DownloadTransfer *transfer)
{
  if (transfer->timer)
    {
      g_source_destroy (transfer->timer);
      g_clear_pointer (&transfer->timer, g_source_unref);
    }
}

static void
reset_request (DownloadTransfer *transfer)
{
  stop_timer (transfer);
  if (transfer->cancel_handler)
    {
      g_cancellable_disconnect (transfer->outer, transfer->cancel_handler);
      transfer->cancel_handler = 0;
    }
  g_clear_object (&transfer->request);
  if (transfer->stream)
    g_input_stream_close (transfer->stream, NULL, NULL);
  g_clear_object (&transfer->stream);
  g_clear_object (&transfer->message);
}

static void
reset_attempt (DownloadTransfer *transfer)
{
  reset_request (transfer);
  g_clear_pointer (&transfer->sink, mesh_net_sink_free);
  g_clear_pointer (&transfer->checksum, g_checksum_free);
  g_clear_pointer (&transfer->md5, g_checksum_free);
  g_clear_pointer (&transfer->body_to_validate, g_byte_array_unref);
  transfer->redirects = 0;
  transfer->status = 0;
  transfer->timed_out = FALSE;
  transfer->conditional = FALSE;
  transfer->retry_without_cache = FALSE;
  transfer->received = 0;
  transfer->content_length = -1;
}

static void
transfer_free (gpointer data)
{
  DownloadTransfer *transfer = data;
  reset_attempt (transfer);
  g_clear_object (&transfer->outer);
  g_free (transfer->uri);
  g_strfreev (transfer->candidates);
  g_free (transfer);
}

static void
download_finalize (GObject *object)
{
  MeshDownload *download = (MeshDownload *) object;
  g_object_unref (download->session);
  g_free (download->uri);
  g_free (download->destination);
  g_free (download->user_agent);
  g_free (download->curseforge_key);
  g_strfreev (download->explicit_mirrors);
  g_clear_pointer (&download->mirrors, mesh_mirrors_unref);
  g_clear_object (&download->cache);
  g_clear_pointer (&download->entry, mesh_cache_entry_unref);
  g_free (download->digest);
  G_OBJECT_CLASS (mesh_download_parent_class)->finalize (object);
}

static void
on_outer_cancelled (GCancellable *cancellable, gpointer data)
{
  (void) cancellable;
  g_cancellable_cancel (data);
}

static gboolean
timed_out (gpointer data)
{
  DownloadTransfer *transfer = data;
  transfer->timed_out = TRUE;
  g_cancellable_cancel (transfer->request);
  return G_SOURCE_REMOVE;
}

static void
start_timer (GTask *task, guint duration)
{
  DownloadTransfer *transfer = g_task_get_task_data (task);
  stop_timer (transfer);
  if (!duration)
    return;
  transfer->timer = g_timeout_source_new (duration);
  g_source_set_callback (transfer->timer, timed_out, transfer, NULL);
  g_source_attach (transfer->timer, g_task_get_context (task));
}

static void start_request (GTask *task);

static void
complete (GTask *task, GBytes *body, gboolean local)
{
  DownloadTransfer *transfer = g_task_get_task_data (task);
  MeshNetResponse *response = g_new0 (MeshNetResponse, 1);
  *response = (MeshNetResponse){ body, g_strdup (transfer->uri), transfer->status, local };
  reset_attempt (transfer);
  g_task_return_pointer (task, response, (GDestroyNotify) mesh_net_response_free);
}

static void
fail_attempt (GTask *task, GError *error, gboolean unreachable, gboolean allow_local)
{
  MeshDownload *download = g_task_get_source_object (task);
  DownloadTransfer *transfer = g_task_get_task_data (task);
  g_autoptr (GError) failure = error;
  stop_timer (transfer);
  if (g_task_return_error_if_cancelled (task))
    {
      reset_attempt (transfer);
      return;
    }

  if (transfer->timed_out)
    {
      g_clear_error (&failure);
      g_set_error_literal (&failure, G_IO_ERROR, G_IO_ERROR_TIMED_OUT, "Download timed out");
      unreachable = TRUE;
      allow_local = FALSE;
    }
  if (allow_local && (download->flags & MESH_DOWNLOAD_ACCEPT_LOCAL) &&
      mesh_net_file_has_data (download->destination))
    {
      complete (task, NULL, TRUE);
      return;
    }
  if (unreachable)
    mesh_mirrors_mark_unreachable (download->mirrors, transfer->candidates[transfer->attempt]);
  if (g_error_matches (failure, G_IO_ERROR, G_IO_ERROR_NOT_FOUND))
    transfer->saw_not_found = TRUE;

  if (transfer->candidates[transfer->attempt + 1])
    {
      reset_attempt (transfer);
      ++transfer->attempt;
      g_set_str (&transfer->uri, transfer->candidates[transfer->attempt]);
      start_request (task);
      return;
    }
  if (unreachable && transfer->saw_not_found)
    {
      g_clear_error (&failure);
      g_set_error_literal (&failure, G_IO_ERROR, G_IO_ERROR_NOT_FOUND, "File was not found on the mirrors");
    }
  reset_attempt (transfer);
  g_task_return_error (task, g_steal_pointer (&failure));
}

static void consume_chunk (GObject *source, GAsyncResult *result, gpointer data);

static void
read_more (GTask *task)
{
  DownloadTransfer *transfer = g_task_get_task_data (task);
  g_input_stream_read_bytes_async (transfer->stream, READ_CHUNK_SIZE, G_PRIORITY_DEFAULT, transfer->request,
                                   consume_chunk, g_object_ref (task));
}

static void
finish_body (GTask *task)
{
  MeshDownload *download = g_task_get_source_object (task);
  DownloadTransfer *transfer = g_task_get_task_data (task);
  g_autoptr (GError) error = NULL;
  GBytes *body = NULL;
  const MeshNetValidation *validation = &download->validation;
  stop_timer (transfer);
  if (transfer->content_length >= 0 && transfer->received != (guint64) transfer->content_length)
    {
      g_set_error_literal (&error, G_IO_ERROR, G_IO_ERROR_PARTIAL_INPUT, "Incomplete HTTP response body");
      fail_attempt (task, g_steal_pointer (&error), FALSE, TRUE);
      return;
    }
  if (validation->require_exact_size && transfer->received != validation->maximum_size)
    {
      g_set_error (&error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA,
                   "Download size is %" G_GUINT64_FORMAT " bytes, expected %" G_GUINT64_FORMAT " bytes",
                   transfer->received, validation->maximum_size);
      fail_attempt (task, g_steal_pointer (&error), FALSE, FALSE);
      return;
    }
  if ((validation->has_maximum_size &&
       !mesh_net_validate_maximum_size (transfer->received, validation->maximum_size, &error)) ||
      (download->digest && !mesh_net_validate_digest (transfer->checksum, download->digest, &error)))
    {
      fail_attempt (task, g_steal_pointer (&error), FALSE, FALSE);
      return;
    }
  if (transfer->body_to_validate)
    {
      g_autoptr (GBytes) bytes = g_byte_array_free_to_bytes (g_steal_pointer (&transfer->body_to_validate));
      if (!download->validate_body (bytes, download->validation_data, &error))
        {
          if (!error)
            g_set_error_literal (&error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "Download failed validation");
          fail_attempt (task, g_steal_pointer (&error), FALSE, FALSE);
          return;
        }
    }
  if (!mesh_net_sink_commit (transfer->sink, transfer->request, &body, &error))
    {
      fail_attempt (task, g_steal_pointer (&error), FALSE, FALSE);
      return;
    }
  if (download->entry)
    {
      SoupMessageHeaders *headers = transfer->message ? soup_message_get_response_headers (transfer->message) : NULL;
      const gchar *etag = headers ? soup_message_headers_get_one (headers, "ETag") : NULL;
      const gchar *last_modified = headers ? soup_message_headers_get_one (headers, "Last-Modified") : NULL;
      const gchar *md5 = g_checksum_get_string (transfer->md5);
      mesh_net_cache_complete (download->cache, download->entry, md5, etag ? etag : "", last_modified);
    }
  complete (task, body, FALSE);
}

static void
consume_chunk (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (GTask) task = data;
  MeshDownload *download = g_task_get_source_object (task);
  DownloadTransfer *transfer = g_task_get_task_data (task);
  g_autoptr (GError) error = NULL;
  g_autoptr (GBytes) chunk = g_input_stream_read_bytes_finish (G_INPUT_STREAM (source), result, &error);
  if (!chunk)
    {
      fail_attempt (task, g_steal_pointer (&error), FALSE, TRUE);
      return;
    }

  gsize length;
  const guint8 *bytes = g_bytes_get_data (chunk, &length);
  if (!length)
    {
      finish_body (task);
      return;
    }
  if (transfer->checksum)
    g_checksum_update (transfer->checksum, bytes, length);
  if (transfer->md5)
    g_checksum_update (transfer->md5, bytes, length);
  transfer->received += length;
  if (download->validation.has_maximum_size &&
      !mesh_net_validate_maximum_size (transfer->received, download->validation.maximum_size, &error))
    {
      fail_attempt (task, g_steal_pointer (&error), FALSE, FALSE);
      return;
    }
  if (transfer->body_to_validate)
    g_byte_array_append (transfer->body_to_validate, bytes, length);
  if (!mesh_net_sink_write (transfer->sink, chunk, transfer->request, &error))
    {
      fail_attempt (task, g_steal_pointer (&error), FALSE, FALSE);
      return;
    }
  start_timer (task, download->stall_timeout_ms);
  if (transfer->progress)
    transfer->progress (transfer->received, transfer->content_length, transfer->progress_data);
  read_more (task);
}

static void
start_body (GTask *task, GInputStream *stream)
{
  MeshDownload *download = g_task_get_source_object (task);
  DownloadTransfer *transfer = g_task_get_task_data (task);
  g_autoptr (GError) error = NULL;
  transfer->stream = stream;
  transfer->sink = download->destination ? mesh_net_sink_for_file (download->destination, &error) : mesh_net_sink_for_bytes ();
  if (!transfer->sink)
    {
      fail_attempt (task, g_steal_pointer (&error), FALSE, FALSE);
      return;
    }
  if (download->digest)
    {
      transfer->checksum = g_checksum_new (download->validation.algorithm);
      if (!transfer->checksum)
        {
          g_set_error_literal (&error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT, "Unsupported checksum algorithm");
          fail_attempt (task, g_steal_pointer (&error), FALSE, FALSE);
          return;
        }
    }
  if (download->entry)
    transfer->md5 = g_checksum_new (G_CHECKSUM_MD5);
  if (download->validate_body)
    transfer->body_to_validate = g_byte_array_new ();
  start_timer (task, download->stall_timeout_ms);
  if (transfer->progress)
    transfer->progress (0, transfer->content_length, transfer->progress_data);
  read_more (task);
}

static gboolean
http_uri (GUri *uri)
{
  const gchar *scheme = uri ? g_uri_get_scheme (uri) : NULL;
  return scheme && g_uri_get_host (uri) && (g_str_equal (scheme, "http") || g_str_equal (scheme, "https"));
}

static gboolean
transport_not_reached (const GError *error)
{
  return g_error_matches (error, G_IO_ERROR, G_IO_ERROR_CONNECTION_REFUSED) ||
         g_error_matches (error, G_IO_ERROR, G_IO_ERROR_HOST_UNREACHABLE) ||
         g_error_matches (error, G_IO_ERROR, G_IO_ERROR_NETWORK_UNREACHABLE) ||
         g_error_matches (error, G_IO_ERROR, G_IO_ERROR_HOST_NOT_FOUND) ||
         g_error_matches (error, G_IO_ERROR, G_IO_ERROR_TIMED_OUT) ||
         (error && error->domain == G_RESOLVER_ERROR);
}

static gboolean
is_redirect (guint status)
{
  return status == 301 || status == 302 || status == 303 || status == 307 || status == 308;
}

static void
received_response (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (GTask) task = data;
  MeshDownload *download = g_task_get_source_object (task);
  DownloadTransfer *transfer = g_task_get_task_data (task);
  g_autoptr (GError) error = NULL;
  g_autoptr (GInputStream) stream = soup_session_send_finish (SOUP_SESSION (source), result, &error);
  if (!stream)
    {
      const gboolean unreachable = transport_not_reached (error);
      fail_attempt (task, g_steal_pointer (&error), unreachable, TRUE);
      return;
    }

  transfer->status = soup_message_get_status (transfer->message);
  SoupMessageHeaders *headers = soup_message_get_response_headers (transfer->message);
  const gchar *location = soup_message_headers_get_one (headers, "Location");
  if (is_redirect (transfer->status) && location && *location)
    {
      GUri *uri = soup_message_get_uri (transfer->message);
      g_autoptr (GUri) target = g_uri_parse_relative (uri, location, SOUP_HTTP_URI_FLAGS, &error);
      const gboolean downgrade = target && g_strcmp0 (g_uri_get_scheme (uri), "https") == 0 &&
                                 g_strcmp0 (g_uri_get_scheme (target), "https") != 0;
      if (http_uri (target) && !downgrade && transfer->redirects < MAX_REDIRECTS)
        {
          ++transfer->redirects;
          g_input_stream_close (stream, NULL, NULL);
          reset_request (transfer);
          g_free (transfer->uri);
          transfer->uri = g_uri_to_string (target);
          start_request (task);
          return;
        }
      if (!error)
        g_set_error_literal (&error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "Download redirect was refused");
      fail_attempt (task, g_steal_pointer (&error), FALSE, FALSE);
      return;
    }

  if (transfer->status == 304 && transfer->conditional)
    {
      if (mesh_net_cache_can_revalidate (download->entry))
        {
          mesh_net_cache_complete (download->cache, download->entry, NULL,
                                   soup_message_headers_get_one (headers, "ETag"),
                                   soup_message_headers_get_one (headers, "Last-Modified"));
          complete (task, NULL, TRUE);
        }
      else
        {
          g_input_stream_close (stream, NULL, NULL);
          reset_request (transfer);
          transfer->retry_without_cache = TRUE;
          start_request (task);
        }
      return;
    }
  if (transfer->status < 200 || transfer->status >= 300)
    {
      const GIOErrorEnum code = transfer->status == 404 ? G_IO_ERROR_NOT_FOUND : G_IO_ERROR_FAILED;
      g_set_error (&error, G_IO_ERROR, code, "HTTP %u: %s", transfer->status,
                   soup_message_get_reason_phrase (transfer->message));
      fail_attempt (task, g_steal_pointer (&error), FALSE, TRUE);
      return;
    }

  const gchar *encoding = soup_message_headers_get_one (headers, "Content-Encoding");
  if (!encoding || g_ascii_strcasecmp (encoding, "identity") == 0)
    {
      if (soup_message_headers_get_encoding (headers) == SOUP_ENCODING_CONTENT_LENGTH)
        transfer->content_length = soup_message_headers_get_content_length (headers);
    }
  start_body (task, g_steal_pointer (&stream));
}

static void
local_response (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (GTask) task = data;
  g_autoptr (GError) error = NULL;
  GFileInputStream *stream = g_file_read_finish (G_FILE (source), result, &error);
  if (stream)
    start_body (task, G_INPUT_STREAM (stream));
  else
    fail_attempt (task, g_steal_pointer (&error), FALSE, TRUE);
}

static void
start_request (GTask *task)
{
  MeshDownload *download = g_task_get_source_object (task);
  DownloadTransfer *transfer = g_task_get_task_data (task);
  if (g_task_return_error_if_cancelled (task))
    return;
  transfer->request = g_cancellable_new ();
  if (transfer->outer)
    transfer->cancel_handler = g_cancellable_connect (transfer->outer, G_CALLBACK (on_outer_cancelled),
                                                      g_object_ref (transfer->request), g_object_unref);
  const guint connect_timeout = download->stall_timeout_ms ? MIN (CONNECT_TIMEOUT_MS, download->stall_timeout_ms) : CONNECT_TIMEOUT_MS;
  start_timer (task, connect_timeout);
  g_autoptr (GError) error = NULL;
  g_autoptr (GUri) uri = g_uri_parse (transfer->uri, SOUP_HTTP_URI_FLAGS, &error);
  if (uri && g_strcmp0 (g_uri_get_scheme (uri), "file") == 0)
    {
      const gchar *host = g_uri_get_host (uri);
      if (!host || !*host || g_ascii_strcasecmp (host, "localhost") == 0)
        {
          g_autoptr (GFile) file = g_file_new_for_uri (transfer->uri);
          g_file_read_async (file, G_PRIORITY_DEFAULT, transfer->request, local_response, g_object_ref (task));
          return;
        }
    }
  if (!http_uri (uri))
    {
      if (!error)
        g_set_error_literal (&error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT, "Unsupported download URI");
      fail_attempt (task, g_steal_pointer (&error), FALSE, FALSE);
      return;
    }

  transfer->message = soup_message_new_from_uri (SOUP_METHOD_GET, uri);
  SoupMessageHeaders *headers = soup_message_get_request_headers (transfer->message);
  soup_message_add_flags (transfer->message, SOUP_MESSAGE_NO_REDIRECT);
  if (download->flags & MESH_DOWNLOAD_FORCE_HTTP1)
    soup_message_set_force_http1 (transfer->message, TRUE);
  if (download->user_agent)
    soup_message_headers_replace (headers, "User-Agent", download->user_agent);
  if (download->curseforge_key && *download->curseforge_key &&
      g_strcmp0 (g_uri_get_scheme (uri), "https") == 0 &&
      g_ascii_strcasecmp (g_uri_get_host (uri), MESH_CURSEFORGE_API_HOST) == 0)
    {
      soup_message_headers_replace (headers, "x-api-key", download->curseforge_key);
      soup_message_headers_replace (headers, "Accept", "application/json");
    }
  transfer->conditional = FALSE;
  if (!transfer->retry_without_cache && !(download->flags & MESH_DOWNLOAD_IGNORE_CACHE) &&
      mesh_net_cache_can_revalidate (download->entry))
    {
      const gchar *etag = mesh_cache_entry_etag (download->entry);
      const gchar *last_modified = mesh_cache_entry_last_modified (download->entry);
      if (etag && *etag)
        {
          soup_message_headers_replace (headers, "If-None-Match", etag);
          transfer->conditional = TRUE;
        }
      if (last_modified && *last_modified)
        {
          soup_message_headers_replace (headers, "If-Modified-Since", last_modified);
          transfer->conditional = TRUE;
        }
    }

  soup_session_send_async (download->session, transfer->message, G_PRIORITY_DEFAULT, transfer->request,
                           received_response, g_object_ref (task));
}

static void
download_run_async (MeshNetAction *action, GCancellable *cancellable, MeshNetProgress progress, gpointer progress_data, GAsyncReadyCallback callback, gpointer data)
{
  MeshDownload *download = (MeshDownload *) action;
  g_autoptr (GTask) task = g_task_new (action, cancellable, callback, data);
  g_task_set_source_tag (task, download_run_async);
  g_task_set_check_cancellable (task, FALSE);
  DownloadTransfer *transfer = g_new0 (DownloadTransfer, 1);
  transfer->outer = cancellable ? g_object_ref (cancellable) : NULL;
  transfer->uri = g_strdup (download->uri);
  transfer->progress = progress;
  transfer->progress_data = progress_data;
  transfer->content_length = -1;
  g_task_set_task_data (task, transfer, transfer_free);
  if (g_task_return_error_if_cancelled (task))
    return;
  if (!(download->flags & MESH_DOWNLOAD_IGNORE_CACHE) &&
      download->entry && !mesh_cache_entry_is_stale (download->entry) &&
      g_file_test (download->destination, G_FILE_TEST_IS_REGULAR))
    {
      complete (task, NULL, TRUE);
      return;
    }

  if (download->explicit_mirrors && download->explicit_mirrors[0])
    transfer->candidates = g_strdupv (download->explicit_mirrors);
  else
    transfer->candidates = mesh_mirrors_candidates (
        download->flags & MESH_DOWNLOAD_NO_MIRRORS ? NULL : download->mirrors, download->uri);
  g_set_str (&transfer->uri, transfer->candidates[0]);
  start_request (task);
}

static MeshNetResponse *
download_run_finish (MeshNetAction *action, GAsyncResult *result, GError **error)
{
  g_return_val_if_fail (g_task_is_valid (result, action), NULL);
  return g_task_propagate_pointer (G_TASK (result), error);
}

static const gchar *
download_name (MeshNetAction *action)
{
  return ((MeshDownload *) action)->uri;
}

static void
mesh_download_class_init (MeshDownloadClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = download_finalize;
  klass->name = download_name;
  klass->run_async = download_run_async;
  klass->run_finish = download_run_finish;
}

static void
mesh_download_init (MeshDownload *download)
{
  (void) download;
}

MeshNetAction *
mesh_download_new (SoupSession *session, const MeshDownloadOptions *options)
{
  g_return_val_if_fail (SOUP_IS_SESSION (session) && options && options->uri && *options->uri, NULL);
  MeshDownload *download = g_object_new (mesh_download_get_type (), NULL);
  download->session = g_object_ref (session);
  download->uri = g_strdup (options->uri);
  const gchar *dest = options->entry ? mesh_cache_entry_path (options->entry) : options->destination;
  download->destination = dest ? mesh_fs_absolute (dest) : NULL;
  download->user_agent = g_strdup (options->user_agent ? options->user_agent : mesh_build_config.user_agent);
  download->curseforge_key = g_strdup (options->curseforge_key);
  download->explicit_mirrors = g_strdupv ((gchar **) options->explicit_mirrors);
  download->mirrors = options->mirrors ? mesh_mirrors_ref (options->mirrors) : NULL;
  download->cache = options->cache ? g_object_ref (options->cache) : NULL;
  download->entry = options->entry ? mesh_cache_entry_ref (options->entry) : NULL;
  download->validation = options->validation;
  download->validation.has_maximum_size |= download->validation.require_exact_size;
  download->digest = g_strdup (options->validation.expected_digest);
  download->validation.expected_digest = download->digest;
  download->flags = options->flags;
  download->stall_timeout_ms = options->stall_timeout_ms;
  download->validate_body = options->validate_body;
  download->validation_data = options->validation_data;
  if (download->validate_body && !download->validation.has_maximum_size)
    {
      download->validation.has_maximum_size = TRUE;
      download->validation.maximum_size = 16 * 1024 * 1024;
    }
  return MESH_NET_ACTION (download);
}
