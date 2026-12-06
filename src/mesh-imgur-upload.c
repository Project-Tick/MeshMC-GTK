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

#include "mesh-imgur-upload.h"
#include "mesh-config.h"

#include <string.h>

#include "mesh-file-system.h"
#include "mesh-imgur-album-creation.h"
#include "mesh-json-post.h"
#include "mesh-json.h"

#define MAX_IMAGE_BYTES (10 * 1024 * 1024)

struct _MeshImgurAction
{
  MeshNetAction parent;
  SoupSession *session;
  MeshScreenshot *shot;
  GPtrArray *shots;
  gchar *uri;
  gchar *authorization;
  gchar *agent;
  gchar *id;
  gchar *delete_hash;
  gboolean active;
};

G_DEFINE_TYPE (MeshImgurAction, mesh_imgur_action, MESH_TYPE_NET_ACTION)

static void
prepare_upload (GTask *task, gpointer source, gpointer unused, GCancellable *cancel)
{
  (void) unused;
  MeshImgurAction *action = MESH_IMGUR_ACTION (source);
  g_autoptr (GError) error = NULL;
  GBytes *image = mesh_fs_read_limited (mesh_screenshot_file (action->shot), MAX_IMAGE_BYTES, cancel, &error);
  if (image && !g_bytes_get_size (image))
    {
      g_clear_pointer (&image, g_bytes_unref);
      g_set_error_literal (&error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "Screenshot file is empty");
    }
  if (image)
    g_task_return_pointer (task, image, (GDestroyNotify) g_bytes_unref);
  else
    g_task_return_error (task, g_steal_pointer (&error));
}

typedef struct
{
  MeshNetProgress progress;
  gpointer data;
} UploadProgress;

static gboolean
parse_response (MeshImgurAction *action, GBytes *bytes, GError **error)
{
  g_autoptr (JsonNode) tree = mesh_json_parse (bytes, TRUE, error);
  if (!tree)
    return FALSE;
  JsonObject *root = mesh_json_require_object (tree, "Imgur response", error);
  if (!root)
    return FALSE;
  gboolean success = FALSE;
  if (!mesh_json_require_boolean (json_object_get_member (root, "success"), "success", &success, error))
    return FALSE;
  if (!success)
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_FAILED, "Imgur declined the request");
      return FALSE;
    }
  JsonObject *data = mesh_json_require_object (json_object_get_member (root, "data"), "data", error);
  if (!data)
    return FALSE;
  const gchar *id = mesh_json_require_string (json_object_get_member (data, "id"), "id", error);
  if (!id)
    return FALSE;
  const gchar *hash = mesh_json_require_string (json_object_get_member (data, "deletehash"), "deletehash", error);
  if (!hash)
    return FALSE;
  const gchar *link = action->shot ? mesh_json_require_url (json_object_get_member (data, "link"), "link", error) : NULL;
  if (action->shot && !link)
    return FALSE;
  if (!*id || !*hash || (link && !g_str_has_prefix (link, "https://") && !g_str_has_prefix (link, "http://")))
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "Invalid Imgur result");
      return FALSE;
    }
  g_free (action->id);
  g_free (action->delete_hash);
  action->id = g_strdup (id);
  action->delete_hash = g_strdup (hash);
  if (action->shot)
    mesh_screenshot_set_upload (action->shot, id, hash, link);
  return TRUE;
}

static void
posted (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (GTask) task = data;
  MeshImgurAction *action = g_task_get_source_object (task);
  g_autoptr (GError) error = NULL;
  guint status;
  g_autoptr (GBytes) response = mesh_http_post_finish (SOUP_SESSION (source), result, &status, &error);
  action->active = FALSE;
  if (!response || !parse_response (action, response, &error))
    {
      g_task_return_error (task, g_steal_pointer (&error));
      return;
    }
  MeshNetResponse *out = g_new0 (MeshNetResponse, 1);
  out->uri = g_strdup (action->uri);
  out->http_status = status;
  /* The private deletion token stays on the action and screenshot. */
  g_task_return_pointer (task, out, (GDestroyNotify) mesh_net_response_free);
}

static void
post (GTask *task, const gchar *type, GBytes *body)
{
  MeshImgurAction *action = g_task_get_source_object (task);
  const UploadProgress *progress = g_task_get_task_data (task);
  const MeshJsonPostOptions options = { .uri = action->uri, .user_agent = action->agent };
  mesh_http_post_async (action->session, &options, type, action->authorization, body,
                        g_task_get_cancellable (task), progress->progress, progress->data, posted, g_object_ref (task));
}

static void
image_ready (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (GTask) task = data;
  MeshImgurAction *action = MESH_IMGUR_ACTION (source);
  g_autoptr (GError) error = NULL;
  g_autoptr (GBytes) image = g_task_propagate_pointer (G_TASK (result), &error);
  if (!image)
    {
      action->active = FALSE;
      g_task_return_error (task, g_steal_pointer (&error));
      return;
    }
  gsize length;
  const guchar *contents = g_bytes_get_data (image, &length);
  g_autofree gchar *base64 = g_base64_encode (contents, length);
  g_autoptr (GBytes) encoded = g_bytes_new (base64, strlen (base64));
  g_autofree gchar *filename = g_file_get_basename (mesh_screenshot_file (action->shot));
  gchar *dot = filename ? strrchr (filename, '.') : NULL;
  if (dot && dot != filename)
    *dot = 0;
  g_autoptr (SoupMultipart) multipart = soup_multipart_new ("multipart/form-data");
  soup_multipart_append_form_file (multipart, "image", NULL, "image/png", encoded);
  soup_multipart_append_form_string (multipart, "type", "base64");
  soup_multipart_append_form_string (multipart, "name", filename ? filename : "screenshot");
  g_autoptr (SoupMessageHeaders) headers = soup_message_headers_new (SOUP_MESSAGE_HEADERS_REQUEST);
  g_autoptr (GBytes) body = NULL;
  soup_multipart_to_message (multipart, headers, &body);
  post (task, soup_message_headers_get_one (headers, "Content-Type"), body);
}

static void
run_async (MeshNetAction *base, GCancellable *cancel, MeshNetProgress progress, gpointer progress_data, GAsyncReadyCallback callback, gpointer data)
{
  MeshImgurAction *action = MESH_IMGUR_ACTION (base);
  g_autoptr (GTask) task = g_task_new (base, cancel, callback, data);
  g_task_set_source_tag (task, run_async);
  if (g_task_return_error_if_cancelled (task))
    return;
  if (action->active)
    {
      g_task_return_new_error (task, G_IO_ERROR, G_IO_ERROR_PENDING, "An Imgur request is already running");
      return;
    }
  g_autoptr (GUri) uri = g_uri_parse (action->uri, G_URI_FLAGS_NONE, NULL);
  if (!uri || g_strcmp0 (g_uri_get_scheme (uri), "https") != 0 || !g_uri_get_host (uri) ||
      !*g_uri_get_host (uri) || g_uri_get_userinfo (uri))
    {
      g_task_return_new_error (task, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT, "Invalid HTTPS URL for Imgur");
      return;
    }
  UploadProgress *report = g_new (UploadProgress, 1);
  *report = (UploadProgress){ progress, progress_data };
  g_task_set_task_data (task, report, g_free);
  if (action->shot)
    {
      action->active = TRUE;
      g_autoptr (GTask) read = g_task_new (action, cancel, image_ready, g_object_ref (task));
      g_task_set_source_tag (read, run_async);
      g_task_run_in_thread (read, prepare_upload);
    }
  else
    {
      g_autoptr (GError) error = NULL;
      g_autoptr (GBytes) body = mesh_imgur_album_form (action->shots, &error);
      if (!body)
        {
          g_task_return_error (task, g_steal_pointer (&error));
          return;
        }
      action->active = TRUE;
      post (task, "application/x-www-form-urlencoded", body);
    }
}

static MeshNetResponse *
finish (MeshNetAction *action, GAsyncResult *result, GError **error)
{
  g_return_val_if_fail (g_task_is_valid (result, action), NULL);
  return g_task_propagate_pointer (G_TASK (result), error);
}
static const gchar *
name (MeshNetAction *action)
{
  return MESH_IMGUR_ACTION (action)->uri;
}
static void
finalize (GObject *object)
{
  MeshImgurAction *action = MESH_IMGUR_ACTION (object);
  g_object_unref (action->session);
  g_clear_object (&action->shot);
  g_clear_pointer (&action->shots, g_ptr_array_unref);
  g_free (action->uri);
  g_free (action->authorization);
  g_free (action->agent);
  g_free (action->id);
  g_free (action->delete_hash);
  G_OBJECT_CLASS (mesh_imgur_action_parent_class)->finalize (object);
}
static void
mesh_imgur_action_class_init (MeshImgurActionClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = finalize;
  MeshNetActionClass *action = MESH_NET_ACTION_CLASS (klass);
  action->name = name;
  action->run_async = run_async;
  action->run_finish = finish;
}
static void
mesh_imgur_action_init (MeshImgurAction *action)
{
  (void) action;
}

static MeshImgurAction *
new_action (SoupSession *session, const MeshImgurOptions *options, const gchar *endpoint)
{
  const gchar *base = options && options->base_uri ? options->base_uri : mesh_build_config.imgur_base_url;
  const gchar *client = options && options->client_id ? options->client_id : mesh_build_config.imgur_client_id;
  MeshImgurAction *action = g_object_new (MESH_TYPE_IMGUR_ACTION, NULL);
  action->session = g_object_ref (session);
  action->uri = g_strconcat (base, g_str_has_suffix (base, "/") ? "" : "/", endpoint, NULL);
  action->authorization = g_strconcat ("Client-ID ", client, NULL);
  action->agent = g_strdup (options ? options->user_agent : NULL);
  return action;
}

MeshImgurAction *
mesh_imgur_upload_new (SoupSession *session, const MeshImgurOptions *options, MeshScreenshot *shot)
{
  MeshImgurAction *action = new_action (session, options, "upload.json");
  action->shot = g_object_ref (shot);
  return action;
}
MeshImgurAction *
mesh_imgur_action_new_album (SoupSession *session, const MeshImgurOptions *options, GPtrArray *shots)
{
  MeshImgurAction *action = new_action (session, options, "album.json");
  action->shots = g_ptr_array_new_with_free_func (g_object_unref);
  for (guint i = 0; shots && i < shots->len; ++i)
    g_ptr_array_add (action->shots, g_object_ref (shots->pdata[i]));
  return action;
}
const gchar *
mesh_imgur_action_id (MeshImgurAction *action)
{
  return action->id;
}
const gchar *
mesh_imgur_action_delete_hash (MeshImgurAction *action)
{
  return action->delete_hash;
}
