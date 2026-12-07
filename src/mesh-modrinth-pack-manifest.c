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

#include "mesh-modrinth-pack-manifest.h"

#include "mesh-i18n.h"
#include "mesh-mod-metadata-index.h"
#include "mesh-modrinth-api.h"
#include "mesh-zip.h"

#define MAX_INDEX_SIZE (16 * 1024 * 1024)
#define MAX_EXPANDED_SIZE (G_GINT64_CONSTANT (16) * 1024 * 1024 * 1024)

typedef struct
{
  gchar *archive;
  gchar *project;
  gchar *version;
  gboolean external;
  gboolean shipped;
} Import;

static void
import_free (gpointer data)
{
  Import *pack = data;
  g_free (pack->archive);
  g_free (pack->project);
  g_free (pack->version);
  g_free (pack);
}

static GHashTable *
components_from_index (JsonObject *index, GError **error)
{
  static const gchar *const names[] = { "minecraft", "forge", "neoforge", "fabric-loader", "quilt-loader" };
  static const gchar *const uids[] = { "net.minecraft", "net.minecraftforge", "net.neoforged", "net.fabricmc.fabric-loader", "org.quiltmc.quilt-loader" };
  JsonObject *deps = mesh_json_require_object (json_object_get_member (index, "dependencies"), "pack dependencies", error);
  if (!deps)
    return NULL;
  g_autoptr (GHashTable) components = g_hash_table_new (g_str_hash, g_str_equal);
  JsonObjectIter iter;
  json_object_iter_init (&iter, deps);
  const gchar *name;
  JsonNode *node;
  while (json_object_iter_next (&iter, &name, &node))
    {
      guint i = 0;
      while (i < G_N_ELEMENTS (names) && !g_str_equal (name, names[i]))
        ++i;
      if (i == G_N_ELEMENTS (names))
        {
          g_set_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "Unknown Modrinth dependency: %s", name);
          return NULL;
        }
      const gchar *version = mesh_json_require_string (node, name, error);
      if (!version)
        return NULL;
      g_hash_table_insert (components, (gpointer) uids[i], (gpointer) version);
    }
  return g_steal_pointer (&components);
}

static GPtrArray *
file_mirrors (JsonObject *file, gboolean outside, const gchar *path, GError **error)
{
  JsonArray *array = mesh_json_require_array (json_object_get_member (file, "downloads"), "file downloads", error);
  if (!array)
    return NULL;
  g_autoptr (GPtrArray) urls = g_ptr_array_new_with_free_func (g_free);
  for (guint i = 0; i < json_array_get_length (array); ++i)
    {
      const gchar *url = mesh_json_require_string (json_array_get_element (array, i), "download URL", NULL);
      g_autoptr (GUri) uri = url ? g_uri_parse (url, G_URI_FLAGS_PARSE_RELAXED, NULL) : NULL;
      if (!uri || g_strcmp0 (g_uri_get_scheme (uri), "https") != 0 || g_uri_get_userinfo (uri))
        continue;
      const gchar *host = g_uri_get_host (uri);
      if (!host || !*host)
        continue;
      if (!outside && !mesh_modrinth_is_mrpack_host (host))
        {
          g_set_error (error, G_IO_ERROR, G_IO_ERROR_PERMISSION_DENIED, "%s downloads from an unapproved host: %s", path, host);
          return NULL;
        }
      g_ptr_array_add (urls, g_uri_to_string (uri));
    }
  if (!urls->len)
    {
      g_set_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "No HTTPS download for %s", path);
      return NULL;
    }
  g_ptr_array_add (urls, NULL);
  return g_steal_pointer (&urls);
}

static gboolean
write_origin (const gchar *game, const gchar *path, GPtrArray *urls, JsonObject *hashes, const MeshNetValidation *validation, GError **error)
{
  g_autofree gchar *parent = g_path_get_dirname (path);
  const gchar *const allowed[] = { "mods", "resourcepacks", "shaderpacks", "texturepacks", "coremods", NULL };
  if (!g_strv_contains (allowed, parent))
    return TRUE;
  for (guint i = 0; i + 1 < urls->len; ++i)
    {
      g_autoptr (GUri) uri = g_uri_parse (urls->pdata[i], G_URI_FLAGS_NONE, NULL);
      if (!uri || g_ascii_strcasecmp (g_uri_get_host (uri), MESH_MODRINTH_CDN_HOST))
        continue;
      g_auto (GStrv) sections = g_strsplit (g_uri_get_path (uri), "/", 6);
      if (g_strv_length (sections) != 6 || !g_str_equal (sections[1], "data") || !g_str_equal (sections[3], "versions"))
        continue;
      g_autofree gchar *directory = g_build_filename (game, parent, NULL);
      g_autofree gchar *basename = g_path_get_basename (path);
      g_autofree gchar *filename = mesh_mod_canonical_filename (basename);
      g_autoptr (MeshModMetadataIndex) index = mesh_mod_metadata_index_new (directory);
      if (!mesh_mod_metadata_index_load (index, error))
        return FALSE;
      MeshModOrigin origin = {
        .filename = filename,
        .name = filename,
        .platform = "modrinth",
        .project_id = sections[2],
        .version_number = sections[4],
        .download_url = urls->pdata[i],
        .sha1 = (gchar *) json_object_get_string_member_with_default (hashes, "sha1", NULL),
        .file_size = validation->require_exact_size ? (gint64) validation->maximum_size : 0,
      };
      return mesh_mod_metadata_index_put (index, &origin, error);
    }
  return TRUE;
}

static const gchar *
client_environment (JsonObject *file)
{
  JsonObject *env = mesh_json_require_object (json_object_get_member (file, "env"), "file environment", NULL);
  return env ? json_object_get_string_member_with_default (env, "client", "required") : "required";
}

static gboolean
download_file (MeshInstanceTask *task, JsonObject *file, const gchar *game, gboolean outside, GHashTable *seen, GCancellable *cancel, GError **error)
{
  const gchar *raw = mesh_json_require_string (json_object_get_member (file, "path"), "file path", error);
  if (!raw)
    return FALSE;
  g_autofree gchar *path = mesh_pack_contents_normalize (raw);
  if (!path)
    {
      g_set_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_FILENAME, "Invalid Modrinth pack path: %s", raw);
      return FALSE;
    }
  const gchar *client = client_environment (file);
  if (g_str_equal (client, "unsupported"))
    return TRUE;
  if (g_str_equal (client, "optional"))
    {
      gchar *disabled = g_strconcat (path, ".disabled", NULL);
      g_free (path);
      path = disabled;
    }
  g_autofree gchar *key = g_utf8_casefold (path, -1);
  g_autofree gchar *destination = mesh_fs_path_inside (game, path);
  if (!destination || !g_hash_table_add (seen, g_steal_pointer (&key)))
    {
      g_set_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_FILENAME, "Duplicate or invalid pack path: %s", raw);
      return FALSE;
    }

  JsonObject *hashes = mesh_json_require_object (json_object_get_member (file, "hashes"), "file hashes", error);
  if (!hashes)
    return FALSE;
  static const gchar *const names[] = { "sha256", "sha512", "sha1" };
  static const GChecksumType types[] = { G_CHECKSUM_SHA256, G_CHECKSUM_SHA512, G_CHECKSUM_SHA1 };
  MeshNetValidation check = { 0 };
  for (guint i = 0; i < G_N_ELEMENTS (names); ++i)
    {
      const gchar *digest = json_object_get_string_member_with_default (hashes, names[i], NULL);
      if (digest && *digest)
        {
          check.algorithm = types[i];
          check.expected_digest = digest;
          break;
        }
    }
  if (!check.expected_digest ||
      strlen (check.expected_digest) != (gsize) g_checksum_type_get_length (check.algorithm) * 2 ||
      strspn (check.expected_digest, "0123456789abcdefABCDEF") != strlen (check.expected_digest))
    {
      g_set_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "Invalid digest for %s", path);
      return FALSE;
    }
  if (json_object_has_member (file, "fileSize"))
    {
      gint64 size;
      if (!mesh_json_require_integer (json_object_get_member (file, "fileSize"), "file size", 0, G_MAXINT64, &size, error))
        return FALSE;
      check.require_exact_size = TRUE;
      check.maximum_size = size;
    }
  g_autoptr (GPtrArray) urls = file_mirrors (file, outside, path, error);
  if (!urls)
    return FALSE;
  g_autofree gchar *name = g_path_get_basename (raw);
  return mesh_pack_download_tracked (task, name, urls->pdata[0], (const gchar *const *) urls->pdata, destination, &check, cancel, error) &&
         write_origin (game, path, urls, hashes, &check, error);
}

static gboolean
install (MeshInstanceTask *task, gpointer data, GCancellable *cancel, GError **error)
{
  const Import *pack = data;
  const gchar *stage = mesh_instance_task_options (task)->staging_path;
  g_autofree gchar *archive = NULL;
  if (g_str_has_prefix (pack->archive, "https://"))
    {
      archive = g_build_filename (stage, ".mesh-import.mrpack", NULL);
      if (!mesh_pack_download_archive (task, pack->archive, archive, cancel, error))
        return FALSE;
    }
  const gchar *source = archive ? archive : pack->archive;
  mesh_pack_report_progress (task, C_ ("InstanceImportTask|", "Extracting modpack"), NULL, 0, 0);
  g_autoptr (GBytes) contents = mesh_zip_read_file (source, "modrinth.index.json", MAX_INDEX_SIZE, NULL, error);
  g_autoptr (JsonNode) document = contents ? mesh_json_parse (contents, TRUE, error) : NULL;
  JsonObject *index = document ? mesh_json_require_object (document, "Modrinth pack", error) : NULL;
  if (!index)
    return FALSE;
  gint64 format;
  if (!mesh_json_require_integer (json_object_get_member (index, "formatVersion"), "formatVersion", 1, 1, &format, error))
    return FALSE;
  if (g_strcmp0 (json_object_get_string_member_with_default (index, "game", NULL), "minecraft") != 0)
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "Expected Minecraft in the Modrinth pack index");
      return FALSE;
    }
  g_autoptr (GHashTable) components = components_from_index (index, error);
  if (!components || !mesh_pack_write_profile (task, components, error))
    return FALSE;
  JsonArray *files = mesh_json_require_array (json_object_get_member (index, "files"), "pack files", error);
  if (!files)
    return FALSE;
  g_autofree gchar *game = g_build_filename (stage, ".minecraft", NULL);
  g_autoptr (GPtrArray) overrides = mesh_zip_extract (source, "overrides/", game, MAX_EXPANDED_SIZE, cancel, NULL, NULL, error);
  if (!overrides)
    return FALSE;
  g_autoptr (GPtrArray) client = mesh_zip_extract (source, "client-overrides/", game, MAX_EXPANDED_SIZE, cancel, NULL, NULL, error);
  if (!client)
    return FALSE;
  g_autoptr (GPtrArray) untrusted = g_ptr_array_new_with_free_func (g_free);
  if (!pack->shipped && !mesh_pack_collect_shipped_mods (game, untrusted, error))
    return FALSE;
  guint count = 0;
  for (guint i = 0; i < json_array_get_length (files); ++i)
    {
      JsonObject *file = mesh_json_require_object (json_array_get_element (files, i), "pack file", error);
      const gchar *path = file ? mesh_json_require_string (json_object_get_member (file, "path"), "pack path", error) : NULL;
      if (!path)
        return FALSE;
      if (g_str_equal (client_environment (file), "unsupported"))
        continue;
      ++count;
      if (!pack->external)
        {
          g_autoptr (GPtrArray) urls = file_mirrors (file, TRUE, path, error);
          if (!urls)
            return FALSE;
          for (guint j = 0; j + 1 < urls->len; ++j)
            {
              g_autoptr (GUri) uri = g_uri_parse (urls->pdata[j], G_URI_FLAGS_PARSE_RELAXED, NULL);
              const gchar *host = uri ? g_uri_get_host (uri) : NULL;
              if (host && !mesh_modrinth_is_mrpack_host (host))
                g_ptr_array_add (untrusted, g_strdup_printf ("%s (%s)", path, host));
            }
        }
    }
  gboolean approved = untrusted->len > 0;
  if (approved)
    {
      g_ptr_array_add (untrusted, NULL);
      MeshPackPrompt prompt = { .untrusted = (const gchar *const *) untrusted->pdata };
      if (!mesh_pack_prompt (task, &prompt, cancel, error))
        return FALSE;
    }
  g_autoptr (GHashTable) seen = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, NULL);
  guint completed = 0;
  const gchar *downloading = C_ ("InstanceImportTask|", "Downloading mods...");
  if (count)
    mesh_pack_report_files (task, downloading, 0, count);
  for (guint i = 0; i < json_array_get_length (files); ++i)
    {
      JsonObject *file = mesh_json_require_object (json_array_get_element (files, i), "pack file", error);
      if (!file || !download_file (task, file, game, pack->external || approved, seen, cancel, error))
        return FALSE;
      if (!g_str_equal (client_environment (file), "unsupported"))
        mesh_pack_report_files (task, downloading, ++completed, count);
    }
  if (archive && !mesh_fs_remove (archive, error))
    return FALSE;
  return mesh_pack_record_source (task, "modrinth", pack->project,
                                  json_object_get_string_member_with_default (index, "name", NULL), pack->version,
                                  json_object_get_string_member_with_default (index, "versionId", NULL), pack->archive, error) &&
         mesh_pack_record_contents (task, error);
}

MeshInstanceTask *
mesh_modrinth_pack_install_new (const gchar *archive, const gchar *project_id, const gchar *version_id, gboolean allow_external, gboolean allow_shipped)
{
  Import *pack = g_new0 (Import, 1);
  pack->archive = g_strdup (archive);
  pack->project = g_strdup (project_id);
  pack->version = g_strdup (version_id);
  pack->external = allow_external;
  pack->shipped = allow_shipped;
  return mesh_pack_install_task_new (install, pack, import_free);
}
