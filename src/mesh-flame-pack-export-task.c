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

#include "mesh-flame-pack-export-task.h"
#include "mesh-content-list-export.h"
#include "mesh-flame-api.h"
#include "mesh-flame-content-model.h"
#include "mesh-flame-fingerprint.h"
#include "mesh-mod-metadata-index.h"

typedef struct
{
  const gchar *path;
  gint64 project;
  gint64 file;
  gchar *sha1;
  guint64 size;
  guint32 fingerprint;
} Candidate;

static void
candidate_free (gpointer data)
{
  Candidate *candidate = data;
  g_free (candidate->sha1);
  g_free (candidate);
}

static gboolean
numeric_id (const gchar *text, gint64 *id)
{
  return text && g_ascii_string_to_signed (text, 10, 1, G_MAXINT64, id, NULL);
}

static gboolean
eligible (const gchar *path)
{
  const gchar *name = strchr (path, '/');
  return name && (g_str_has_prefix (path, "mods/") || g_str_has_prefix (path, "resourcepacks/")) &&
         name[1] && name[1] != '.' && !strchr (name + 1, '/');
}

static JsonObject *
post (const gchar *uri, const gchar *key, JsonArray *array, GCancellable *cancel)
{
  JsonObject *object = json_object_new ();
  json_object_set_array_member (object, key, array);
  g_autoptr (JsonNode) node = json_node_new (JSON_NODE_OBJECT);
  json_node_take_object (node, object);
  g_autoptr (GBytes) body = mesh_json_to_text (node, FALSE);
  g_autoptr (GBytes) response = mesh_pack_post_json (uri, TRUE, body, cancel, NULL);
  g_autoptr (JsonNode) document = response ? mesh_json_parse (response, TRUE, NULL) : NULL;
  JsonObject *root = document ? mesh_json_require_object (document, "CurseForge response", NULL) : NULL;
  return root ? json_object_ref (root) : NULL;
}

static void
match_pending (GPtrArray *pending, JsonArray *fingerprints, GCancellable *cancel)
{
  if (!pending->len)
    {
      json_array_unref (fingerprints);
      return;
    }
  g_autoptr (JsonObject) reply = post (mesh_curseforge_fingerprints_uri (), "fingerprints", fingerprints, cancel);
  JsonObject *data = reply ? mesh_json_require_object (json_object_get_member (reply, "data"), "fingerprints", NULL) : NULL;
  JsonArray *matches = data ? mesh_json_require_array (json_object_get_member (data, "exactMatches"), "fingerprint matches", NULL) : NULL;
  for (guint i = 0; matches && i < json_array_get_length (matches); ++i)
    {
      JsonObject *match = mesh_json_require_object (json_array_get_element (matches, i), "match", NULL);
      JsonObject *file = match ? mesh_json_require_object (json_object_get_member (match, "file"), "matched file", NULL) : NULL;
      if (!file || !json_object_get_boolean_member_with_default (file, "isAvailable", TRUE))
        continue;
      const gint64 fingerprint = json_object_get_int_member_with_default (file, "fileFingerprint", -1);
      const gint64 size = json_object_get_int_member_with_default (file, "fileLength", -1);
      const gint64 project = json_object_get_int_member_with_default (file, "modId", 0);
      const gint64 id = json_object_get_int_member_with_default (file, "id", 0);
      const gchar *sha1 = mesh_curseforge_sha1 (file);
      if (fingerprint < 0 || size < 0 || project <= 0 || id <= 0 || !sha1)
        continue;
      for (guint j = 0; j < pending->len; ++j)
        {
          Candidate *candidate = pending->pdata[j];
          if (candidate->fingerprint == (guint64) fingerprint && candidate->size == (guint64) size &&
              g_ascii_strcasecmp (candidate->sha1, sha1) == 0)
            {
              candidate->project = project;
              candidate->file = id;
            }
        }
    }
}

static JsonObject *
manifest_new (const MeshPackExportOptions *options, GHashTable *components)
{
  JsonObject *manifest = json_object_new ();
  json_object_set_string_member (manifest, "manifestType", "minecraftModpack");
  json_object_set_int_member (manifest, "manifestVersion", 1);
  json_object_set_string_member (manifest, "name", options->name);
  json_object_set_string_member (manifest, "version", options->version);
  json_object_set_string_member (manifest, "author", options->author ? options->author : "");
  json_object_set_string_member (manifest, "overrides", "overrides");
  JsonObject *minecraft = json_object_new ();
  json_object_set_object_member (manifest, "minecraft", minecraft);
  const gchar *game = g_hash_table_lookup (components, "net.minecraft");
  json_object_set_string_member (minecraft, "version", game);
  if (options->recommended_memory)
    json_object_set_int_member (minecraft, "recommendedRam", options->recommended_memory);
  JsonArray *loaders = json_array_new ();
  json_object_set_array_member (minecraft, "modLoaders", loaders);
  const gchar *const prefixes[] = { "forge-", "neoforge-", "fabric-", "quilt-" };
  const gchar *const names[] = { "net.minecraftforge", "net.neoforged", "net.fabricmc.fabric-loader", "org.quiltmc.quilt-loader" };
  for (guint i = 0; i < G_N_ELEMENTS (names); ++i)
    {
      const gchar *version = g_hash_table_lookup (components, names[i]);
      if (!version)
        continue;
      gboolean legacy_neoforge = g_str_equal (names[i], "net.neoforged") && g_str_equal (game, "1.20.1") &&
                                 !g_str_has_prefix (version, "1.20.1-");
      g_autofree gchar *id = g_strconcat (prefixes[i], legacy_neoforge ? "1.20.1-" : "", version, NULL);
      JsonObject *loader = json_object_new ();
      json_object_set_string_member (loader, "id", id);
      json_object_set_boolean_member (loader, "primary", json_array_get_length (loaders) == 0);
      json_array_add_object_element (loaders, loader);
    }
  return manifest;
}

static GBytes *
render_modlist (GPtrArray *candidates, gboolean offline, GCancellable *cancel)
{
  JsonArray *ids = json_array_new ();
  g_autoptr (GHashTable) seen = g_hash_table_new_full (g_int64_hash, g_int64_equal, g_free, NULL);
  for (guint i = 0; i < candidates->len; ++i)
    {
      const Candidate *candidate = candidates->pdata[i];
      if (candidate->project && !g_hash_table_contains (seen, &candidate->project))
        {
          gint64 *id = g_new (gint64, 1);
          *id = candidate->project;
          g_hash_table_add (seen, id);
          json_array_add_int_element (ids, *id);
        }
    }
  g_autoptr (JsonObject) reply = NULL;
  if (!offline && json_array_get_length (ids))
    reply = post (mesh_curseforge_projects_uri (), "modIds", ids, cancel);
  else
    json_array_unref (ids);
  JsonArray *objects = reply ? mesh_json_require_array (json_object_get_member (reply, "data"), "CurseForge projects", NULL) : NULL;
  g_autoptr (GPtrArray) list = g_ptr_array_new_with_free_func (g_free);
  g_autoptr (GPtrArray) owned = g_ptr_array_new_with_free_func (g_object_unref);
  g_autoptr (GPtrArray) authors = g_ptr_array_new_with_free_func ((GDestroyNotify) g_strfreev);
  g_autoptr (GPtrArray) text = g_ptr_array_new_with_free_func (g_free);
  g_hash_table_remove_all (seen);
  for (guint i = 0; i < candidates->len; ++i)
    {
      const Candidate *candidate = candidates->pdata[i];
      if (!candidate->project || g_hash_table_contains (seen, &candidate->project))
        continue;
      gint64 *key = g_new (gint64, 1);
      *key = candidate->project;
      g_hash_table_add (seen, key);
      MeshContentListItem *item = g_new0 (MeshContentListItem, 1);
      g_ptr_array_add (list, item);
      for (guint j = 0; objects && j < json_array_get_length (objects); ++j)
        {
          JsonObject *object = mesh_json_require_object (json_array_get_element (objects, j), "CurseForge project", NULL);
          if (!object || json_object_get_int_member_with_default (object, "id", 0) != candidate->project)
            continue;
          MeshContentProject *project = mesh_curseforge_parse_project (object);
          if (!project)
            break;
          g_ptr_array_add (owned, project);
          const MeshContentProjectInfo *info = mesh_content_project_info (project);
          item->name = info->name;
          item->url = info->website;
          if (info->authors && *info->authors)
            {
              gchar **names = g_strsplit (info->authors, ", ", -1);
              g_ptr_array_add (authors, names);
              item->authors = (const gchar *const *) names;
            }
          break;
        }
      if (!item->name)
        {
          gchar *id = g_strdup_printf ("%" G_GINT64_FORMAT, candidate->project);
          item->name = strrchr (candidate->path, '/') + 1;
          item->url = mesh_curseforge_project_page_uri (id);
          g_ptr_array_add (text, id);
          g_ptr_array_add (text, (gchar *) item->url);
        }
    }
  gchar *markup = mesh_content_list_render (list, MESH_LIST_HTML, MESH_LIST_AUTHORS | MESH_LIST_URL);
  return g_bytes_new_take (markup, strlen (markup));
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
  g_autoptr (GPtrArray) candidates = g_ptr_array_new_with_free_func (candidate_free);
  g_autoptr (GPtrArray) pending = g_ptr_array_new ();
  g_autoptr (JsonArray) fingerprints = json_array_new ();
  g_autoptr (GHashTable) indexes = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, g_object_unref);
  for (guint i = 0; i < paths->len; ++i)
    {
      const gchar *relative = paths->pdata[i];
      if (!eligible (relative))
        continue;
      g_autofree gchar *path = g_build_filename (options->game_root, relative, NULL);
      if (!g_file_test (path, G_FILE_TEST_IS_REGULAR))
        continue;
      Candidate *candidate = g_new0 (Candidate, 1);
      candidate->path = relative;
      g_ptr_array_add (candidates, candidate);
      if (!mesh_pack_hash_file (path, cancel, &candidate->sha1, NULL, &candidate->size, error))
        return FALSE;
      g_autofree gchar *parent = g_path_get_dirname (path);
      MeshModMetadataIndex *index = g_hash_table_lookup (indexes, parent);
      if (!index)
        {
          index = mesh_mod_metadata_index_new (parent);
          mesh_mod_metadata_index_load (index, NULL);
          g_hash_table_insert (indexes, g_steal_pointer (&parent), index);
        }
      g_autoptr (MeshModOrigin) origin = mesh_mod_metadata_index_get (index, strrchr (relative, '/') + 1);
      if (origin && g_strcmp0 (origin->platform, "curseforge") == 0 && origin->sha1 &&
          g_ascii_strcasecmp (origin->sha1, candidate->sha1) == 0 &&
          numeric_id (origin->project_id, &candidate->project) && numeric_id (origin->version_id, &candidate->file))
        continue;
      candidate->project = 0;
      if (options->offline)
        continue;
      if (!mesh_flame_fingerprint_file (path, &candidate->fingerprint, cancel, error))
        return FALSE;
      g_ptr_array_add (pending, candidate);
      json_array_add_int_element (fingerprints, candidate->fingerprint);
    }
  match_pending (pending, g_steal_pointer (&fingerprints), cancel);
  g_autoptr (JsonObject) manifest = manifest_new (options, components);
  JsonArray *files = json_array_new ();
  json_object_set_array_member (manifest, "files", files);
  g_autoptr (GHashTable) downloaded = g_hash_table_new (g_str_hash, g_str_equal);
  g_autoptr (GHashTable) references = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, NULL);
  for (guint i = 0; i < candidates->len; ++i)
    {
      const Candidate *candidate = candidates->pdata[i];
      if (!candidate->project || !candidate->file)
        continue;
      g_autofree gchar *key = g_strdup_printf ("%" G_GINT64_FORMAT ":%" G_GINT64_FORMAT, candidate->project, candidate->file);
      JsonObject *record = g_hash_table_lookup (references, key);
      const gboolean optional = options->disabled_optional && g_str_has_suffix (candidate->path, ".disabled");
      if (record)
        {
          if (!optional)
            json_object_set_boolean_member (record, "required", TRUE);
        }
      else
        {
          record = json_object_new ();
          json_object_set_int_member (record, "projectID", candidate->project);
          json_object_set_int_member (record, "fileID", candidate->file);
          json_object_set_boolean_member (record, "required", !optional);
          json_array_add_object_element (files, record);
          g_hash_table_insert (references, g_steal_pointer (&key), record);
        }
      g_hash_table_add (downloaded, (gpointer) candidate->path);
    }
  g_autoptr (JsonNode) node = json_node_new (JSON_NODE_OBJECT);
  json_node_take_object (node, g_steal_pointer (&manifest));
  g_autoptr (GBytes) bytes = mesh_json_to_text (node, TRUE);
  g_autoptr (GBytes) modlist = render_modlist (candidates, options->offline, cancel);
  return mesh_pack_write_export (options, paths, downloaded, "manifest.json", bytes, modlist, cancel, error);
}

MeshTask *
mesh_flame_pack_export_new (const MeshPackExportOptions *options)
{
  return mesh_pack_export_task_new (options, export_pack);
}
