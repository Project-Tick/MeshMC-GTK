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

#include "mesh-modrinth-pack-export-task.h"
#include "mesh-mod-metadata-index.h"
#include "mesh-modrinth-api.h"
#include "mesh-modrinth-hash-lookup-request.h"

static gboolean
eligible (const gchar *path)
{
  static const gchar *const roots[] = { "mods/", "resourcepacks/", "shaderpacks/", "texturepacks/", "coremods/" };
  for (guint i = 0; i < G_N_ELEMENTS (roots); ++i)
    if (g_str_has_prefix (path, roots[i]) && !strchr (path + strlen (roots[i]), '/') && path[strlen (roots[i])] != '.')
      return TRUE;
  g_autofree gchar *enabled = mesh_pack_contents_canonical (path);
  return enabled && g_str_has_suffix (enabled, ".zip") && strstr (enabled, "/datapacks/") != NULL;
}

static gboolean
valid_url (const gchar *text)
{
  g_autoptr (GUri) uri = text && !strpbrk (text, " \t\r\n") ? g_uri_parse (text, G_URI_FLAGS_NONE, NULL) : NULL;
  return uri && !g_uri_get_userinfo (uri) && g_strcmp0 (g_uri_get_scheme (uri), "https") == 0 &&
         mesh_modrinth_is_mrpack_host (g_uri_get_host (uri));
}

static gchar *
verified_remote (const gchar *sha1, const gchar *sha512, GCancellable *cancel)
{
  g_autofree gchar *uri = mesh_modrinth_version_by_hash_uri (sha1);
  g_autoptr (GBytes) bytes = mesh_pack_fetch_bytes (uri, FALSE, cancel, NULL);
  g_autoptr (JsonNode) doc = bytes ? mesh_json_parse (bytes, TRUE, NULL) : NULL;
  JsonObject *version = doc ? mesh_json_require_object (doc, "Modrinth version", NULL) : NULL;
  JsonArray *files = version ? mesh_json_require_array (json_object_get_member (version, "files"), "Modrinth files", NULL) : NULL;
  for (guint i = 0; files && i < json_array_get_length (files); ++i)
    {
      JsonObject *file = mesh_json_require_object (json_array_get_element (files, i), "Modrinth file", NULL);
      JsonObject *digests = file ? mesh_json_require_object (json_object_get_member (file, "hashes"), "file hashes", NULL) : NULL;
      if (!digests)
        continue;
      const gchar *hash = json_object_get_string_member_with_default (digests, "sha1", "");
      const gchar *strong = json_object_get_string_member_with_default (digests, "sha512", "");
      const gchar *address = json_object_get_string_member_with_default (file, "url", "");
      if (valid_url (address) && g_ascii_strcasecmp (hash, sha1) == 0 && (!*strong || g_ascii_strcasecmp (strong, sha512) == 0))
        return g_strdup (address);
    }
  return NULL;
}

static gchar *
lookup_recorded_url (const gchar *path, const gchar *sha1, GHashTable *indexes)
{
  g_autofree gchar *folder = g_path_get_dirname (path);
  MeshModMetadataIndex *index = g_hash_table_lookup (indexes, folder);
  if (!index)
    {
      index = mesh_mod_metadata_index_new (folder);
      mesh_mod_metadata_index_load (index, NULL);
      g_hash_table_insert (indexes, g_steal_pointer (&folder), index);
    }
  g_autofree gchar *filename = g_path_get_basename (path);
  g_autoptr (MeshModOrigin) origin = mesh_mod_metadata_index_get (index, filename);
  if (origin && origin->sha1 && g_ascii_strcasecmp (origin->sha1, sha1) == 0 && valid_url (origin->download_url))
    return g_strdup (origin->download_url);
  return NULL;
}

typedef struct
{
  const gchar *relative;
  gchar *sha1;
  gchar *sha512;
  gchar *uri;
  guint64 size;
  gboolean disabled;
} Candidate;

static void
candidate_free (gpointer data)
{
  Candidate *candidate = data;
  g_free (candidate->sha1);
  g_free (candidate->sha512);
  g_free (candidate->uri);
  g_free (candidate);
}

static void
lookup_batch (GPtrArray *pending, GCancellable *cancel)
{
  if (!pending->len)
    return;
  g_autoptr (GPtrArray) digests = g_ptr_array_new ();
  JsonArray *array = json_array_new ();
  for (guint i = 0; i < pending->len; ++i)
    {
      const Candidate *candidate = pending->pdata[i];
      g_ptr_array_add (digests, candidate->sha512);
      json_array_add_string_element (array, candidate->sha512);
    }
  g_ptr_array_add (digests, NULL);
  g_autoptr (JsonNode) request = json_node_new (JSON_NODE_OBJECT);
  JsonObject *query = json_object_new ();
  json_node_take_object (request, query);
  json_object_set_array_member (query, "hashes", array);
  json_object_set_string_member (query, "algorithm", "sha512");
  g_autoptr (GBytes) body = mesh_json_to_text (request, FALSE);
  g_autoptr (GBytes) response = mesh_pack_post_json (mesh_modrinth_version_files_uri (), FALSE, body, cancel, NULL);
  g_autoptr (GPtrArray) found = response ? mesh_modrinth_hash_lookup_parse (response, (const gchar *const *) digests->pdata, NULL) : NULL;
  for (guint i = 0; i < pending->len && !g_cancellable_is_cancelled (cancel); ++i)
    {
      Candidate *candidate = pending->pdata[i];
      JsonObject *file = found ? found->pdata[i] : NULL;
      const gchar *url = file ? json_object_get_string_member_with_default (file, "url", NULL) : NULL;
      if (valid_url (url))
        candidate->uri = g_strdup (url);
      else if (!found)
        candidate->uri = verified_remote (candidate->sha1, candidate->sha512, cancel);
    }
}

static gboolean
export_pack (const MeshPackExportOptions *options, GCancellable *cancel, GError **error)
{
  g_autoptr (GHashTable) components = mesh_pack_export_components (options->instance_root, error);
  if (!components)
    return FALSE;
  g_autoptr (GPtrArray) paths = mesh_zip_collect_files (options->game_root, options->exclude, options->filter_data, error);
  if (!paths)
    return FALSE;
  g_autoptr (JsonObject) manifest = json_object_new ();
  json_object_set_int_member (manifest, "formatVersion", 1);
  json_object_set_string_member (manifest, "game", "minecraft");
  json_object_set_string_member (manifest, "name", options->name);
  json_object_set_string_member (manifest, "versionId", options->version);
  mesh_json_write_string (manifest, "summary", options->description);
  JsonObject *dependencies = json_object_new ();
  json_object_set_object_member (manifest, "dependencies", dependencies);
  const gchar *const keys[] = { "minecraft", "forge", "neoforge", "fabric-loader", "quilt-loader" };
  const gchar *const uids[] = { "net.minecraft", "net.minecraftforge", "net.neoforged", "net.fabricmc.fabric-loader", "org.quiltmc.quilt-loader" };
  for (guint i = 0; i < G_N_ELEMENTS (keys); ++i)
    mesh_json_write_string (dependencies, keys[i], g_hash_table_lookup (components, uids[i]));
  JsonArray *files = json_array_new ();
  json_object_set_array_member (manifest, "files", files);
  g_autoptr (GHashTable) downloaded = g_hash_table_new (g_str_hash, g_str_equal);
  g_autoptr (GHashTable) indexes = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, g_object_unref);
  g_autoptr (GPtrArray) candidates = g_ptr_array_new_with_free_func (candidate_free);
  g_autoptr (GPtrArray) pending = g_ptr_array_new ();
  g_autoptr (GHashTable) included = g_hash_table_new (g_str_hash, g_str_equal);
  for (guint i = 0; i < paths->len; ++i)
    g_hash_table_add (included, paths->pdata[i]);
  for (guint i = 0; i < paths->len; ++i)
    {
      if (g_cancellable_set_error_if_cancelled (cancel, error))
        return FALSE;
      const gchar *relative = paths->pdata[i];
      if (!eligible (relative))
        continue;
      g_autofree gchar *path = g_build_filename (options->game_root, relative, NULL);
      if (!g_file_test (path, G_FILE_TEST_IS_REGULAR))
        continue;
      const gboolean disabled = g_str_has_suffix (relative, ".disabled");
      if (disabled)
        {
          g_autofree gchar *enabled = mesh_pack_contents_canonical (relative);
          if (!options->disabled_optional || g_hash_table_contains (included, enabled))
            continue;
        }
      Candidate *candidate = g_new0 (Candidate, 1);
      candidate->relative = relative;
      candidate->disabled = disabled;
      g_ptr_array_add (candidates, candidate);
      if (!mesh_pack_hash_file (path, cancel, &candidate->sha1, &candidate->sha512, &candidate->size, error))
        return FALSE;
      candidate->uri = lookup_recorded_url (path, candidate->sha1, indexes);
      if (!candidate->uri && !options->offline)
        g_ptr_array_add (pending, candidate);
    }
  lookup_batch (pending, cancel);
  for (guint i = 0; i < candidates->len; ++i)
    {
      const Candidate *candidate = candidates->pdata[i];
      if (!candidate->uri)
        continue;
      g_autofree gchar *enabled = candidate->disabled ? mesh_pack_contents_canonical (candidate->relative) : g_strdup (candidate->relative);
      JsonObject *entry = json_object_new ();
      json_object_set_string_member (entry, "path", enabled);
      json_object_set_int_member (entry, "fileSize", candidate->size);
      json_object_set_object_member (entry, "hashes", json_object_new ());
      JsonObject *hashes = json_object_get_object_member (entry, "hashes");
      json_object_set_string_member (hashes, "sha1", candidate->sha1);
      json_object_set_string_member (hashes, "sha512", candidate->sha512);
      mesh_json_write_string_list (entry, "downloads", (const gchar *const[]){ candidate->uri, NULL });
      if (candidate->disabled)
        {
          JsonObject *env = json_object_new ();
          json_object_set_string_member (env, "client", "optional");
          json_object_set_string_member (env, "server", "optional");
          json_object_set_object_member (entry, "env", env);
        }
      json_array_add_object_element (files, entry);
      g_hash_table_add (downloaded, (gpointer) candidate->relative);
    }
  g_autoptr (JsonNode) node = json_node_new (JSON_NODE_OBJECT);
  json_node_take_object (node, g_steal_pointer (&manifest));
  g_autoptr (GBytes) bytes = mesh_json_to_text (node, TRUE);
  return mesh_pack_write_export (options, paths, downloaded, "modrinth.index.json", bytes, NULL, cancel, error);
}

MeshTask *
mesh_modrinth_pack_export_new (const MeshPackExportOptions *options)
{
  return mesh_pack_export_task_new (options, export_pack);
}
