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

#include "mesh-modrinth-hash-lookup-request.h"

#include "mesh-modrinth-api.h"

#ifdef MESH_MODPLATFORM_HTTP
#include "mesh-json-post.h"
#endif

static void
file_unref (gpointer data)
{
  if (data)
    json_object_unref (data);
}

static gchar *
normalize_hash (const gchar *hash, GError **error)
{
  if (strlen (hash) != 128 || strspn (hash, "0123456789abcdefABCDEF") != 128)
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "Invalid Modrinth SHA-512 digest");
      return NULL;
    }
  return g_ascii_strdown (hash, -1);
}

GPtrArray *
mesh_modrinth_hash_lookup_parse (GBytes *body, const gchar *const *hashes, GError **error)
{
  g_autoptr (JsonNode) root = mesh_json_parse (body, TRUE, error);
  JsonObject *versions = root ? mesh_json_require_object (root, "Modrinth version files", error) : NULL;
  if (!versions)
    return NULL;
  g_autoptr (GPtrArray) matches = g_ptr_array_new_with_free_func (file_unref);
  for (guint i = 0; hashes && hashes[i]; ++i)
    {
      g_autofree gchar *hash = normalize_hash (hashes[i], error);
      if (!hash)
        return NULL;
      JsonNode *version = json_object_get_member (versions, hash);
      if (!version)
        {
          g_ptr_array_add (matches, NULL);
          continue;
        }
      JsonObject *result = mesh_json_require_object (version, "Modrinth version", error);
      if (!result)
        return NULL;
      JsonArray *files = mesh_json_require_array (json_object_get_member (result, "files"), "Modrinth files", error);
      if (!files)
        return NULL;
      JsonObject *match = NULL;
      for (guint j = 0; j < json_array_get_length (files); ++j)
        {
          JsonObject *file = mesh_json_require_object (json_array_get_element (files, j), "Modrinth file", error);
          if (!file)
            return NULL;
          JsonObject *digests = mesh_json_require_object (json_object_get_member (file, "hashes"), "Modrinth file hashes", error);
          if (!digests)
            return NULL;
          const gchar *sha512 = mesh_json_require_string (json_object_get_member (digests, "sha512"), "sha512", error);
          if (!sha512)
            return NULL;
          if (g_ascii_strcasecmp (sha512, hash) == 0)
            match = file;
        }
      g_ptr_array_add (matches, match ? json_object_ref (match) : NULL);
    }
  return g_steal_pointer (&matches);
}

#ifdef MESH_MODPLATFORM_HTTP
static void
post_finished (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (GTask) task = data;
  g_autoptr (GError) error = NULL;
  g_autoptr (GBytes) body = mesh_json_post_finish (SOUP_SESSION (source), result, &error);
  const gchar *const *hashes = g_task_get_task_data (task);
  GPtrArray *matches = body ? mesh_modrinth_hash_lookup_parse (body, hashes, &error) : NULL;
  if (matches)
    g_task_return_pointer (task, matches, (GDestroyNotify) g_ptr_array_unref);
  else
    g_task_return_error (task, g_steal_pointer (&error));
}

void
mesh_modrinth_hash_lookup_async (SoupSession *session, const gchar *const *hashes, GCancellable *cancellable, MeshNetProgress progress, gpointer progress_data, GAsyncReadyCallback callback, gpointer data)
{
  g_autoptr (GTask) task = g_task_new (session, cancellable, callback, data);
  if (g_task_return_error_if_cancelled (task))
    return;
  g_autoptr (GError) error = NULL;
  g_autoptr (JsonArray) list = json_array_new ();
  for (guint i = 0; hashes && hashes[i]; ++i)
    {
      g_autofree gchar *hash = normalize_hash (hashes[i], &error);
      if (!hash)
        {
          g_task_return_error (task, g_steal_pointer (&error));
          return;
        }
      json_array_add_string_element (list, hash);
    }
  if (!json_array_get_length (list))
    {
      g_task_return_pointer (task, g_ptr_array_new (), (GDestroyNotify) g_ptr_array_unref);
      return;
    }
  g_task_set_task_data (task, g_strdupv ((gchar **) hashes), (GDestroyNotify) g_strfreev);
  g_autoptr (JsonNode) payload = json_node_new (JSON_NODE_OBJECT);
  JsonObject *object = json_object_new ();
  json_node_take_object (payload, object);
  json_object_set_array_member (object, "hashes", g_steal_pointer (&list));
  json_object_set_string_member (object, "algorithm", "sha512");
  g_autoptr (GBytes) body = mesh_json_to_text (payload, FALSE);
  const MeshJsonPostOptions options = { .uri = mesh_modrinth_version_files_uri () };
  mesh_json_post_async (session, &options, body, cancellable, progress, progress_data, post_finished, g_object_ref (task));
}

GPtrArray *
mesh_modrinth_hash_lookup_finish (SoupSession *session, GAsyncResult *result, GError **error)
{
  g_return_val_if_fail (g_task_is_valid (result, session), NULL);
  return g_task_propagate_pointer (G_TASK (result), error);
}
#endif
