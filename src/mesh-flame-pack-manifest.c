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

#include "mesh-flame-pack-manifest.h"
#include "mesh-file-resolving-task.h"
#include "mesh-i18n.h"
#include "mesh-json-format.h"
#include "mesh-pack-profile.h"
#include "mesh-zip.h"

static void
file_free (gpointer data)
{
  MeshFlameManifestFile *file = data;
  g_free (file->project);
  g_free (file->file);
  g_free (file);
}

void
mesh_flame_manifest_free (MeshFlameManifest *pack)
{
  g_free (pack->name);
  g_free (pack->version);
  g_free (pack->author);
  g_free (pack->overrides);
  g_ptr_array_unref (pack->files);
  g_hash_table_unref (pack->components);
  g_free (pack);
}

static gboolean
read_loader (MeshFlameManifest *pack, JsonObject *loader, GError **error)
{
  static const gchar *const prefixes[] = { "forge-", "neoforge-", "fabric-", "quilt-" };
  static const gchar *const uids[] = { "net.minecraftforge", "net.neoforged", "net.fabricmc.fabric-loader", "org.quiltmc.quilt-loader" };
  const gchar *id = mesh_json_require_string (json_object_get_member (loader, "id"), "loader id", error);
  if (!id)
    return FALSE;
  for (guint i = 0; i < G_N_ELEMENTS (prefixes); ++i)
    if (g_str_has_prefix (id, prefixes[i]) && id[strlen (prefixes[i])])
      {
        const gchar *version = id + strlen (prefixes[i]);
        if (g_str_equal (uids[i], "net.neoforged") && g_str_has_prefix (version, "1.20.1-") && version[7])
          version += 7;
        g_hash_table_insert (pack->components, (gpointer) uids[i], g_strdup (version));
        return TRUE;
      }
  return TRUE;
}

MeshFlameManifest *
mesh_flame_manifest_parse (GBytes *bytes, GError **error)
{
  g_autoptr (JsonNode) doc = mesh_json_parse (bytes, TRUE, error);
  JsonObject *root = doc ? mesh_json_require_object (doc, "CurseForge manifest", error) : NULL;
  if (!root)
    return NULL;
  if (g_strcmp0 (json_object_get_string_member_with_default (root, "manifestType", NULL), "minecraftModpack") != 0)
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "Not a Minecraft CurseForge manifest");
      return NULL;
    }
  gint64 format;
  if (!mesh_json_require_integer (json_object_get_member (root, "manifestVersion"), "manifestVersion", 1, 1, &format, error))
    return NULL;
  JsonObject *mc = mesh_json_require_object (json_object_get_member (root, "minecraft"), "minecraft", error);
  const gchar *game = mc ? mesh_json_require_string (json_object_get_member (mc, "version"), "Minecraft version", error) : NULL;
  if (!game)
    return NULL;
  g_autoptr (MeshFlameManifest) pack = g_new0 (MeshFlameManifest, 1);
  pack->components = g_hash_table_new_full (g_str_hash, g_str_equal, NULL, g_free);
  pack->files = g_ptr_array_new_with_free_func (file_free);
  pack->name = g_strdup (json_object_get_string_member_with_default (root, "name", "Unnamed"));
  pack->version = g_strdup (json_object_get_string_member_with_default (root, "version", ""));
  pack->author = g_strdup (json_object_get_string_member_with_default (root, "author", "Anonymous Coward"));
  pack->overrides = mesh_pack_contents_normalize (json_object_get_string_member_with_default (root, "overrides", "overrides"));
  if (!pack->overrides)
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_FILENAME, "Invalid CurseForge overrides directory");
      return NULL;
    }
  gchar *game_version = g_strdup (game);
  gsize length = strlen (game_version);
  while (length && game_version[length - 1] == '.')
    game_version[--length] = '\0';
  g_hash_table_insert (pack->components, "net.minecraft", game_version);
  JsonArray *loaders = NULL;
  if (json_object_has_member (mc, "modLoaders"))
    {
      loaders = mesh_json_require_array (json_object_get_member (mc, "modLoaders"), "loaders", error);
      if (!loaders)
        return NULL;
    }
  for (guint i = 0; loaders && i < json_array_get_length (loaders); ++i)
    {
      JsonObject *loader = mesh_json_require_object (json_array_get_element (loaders, i), "mod loader", error);
      if (!loader || !read_loader (pack, loader, error))
        return NULL;
    }
  if (g_strcmp0 (g_hash_table_lookup (pack->components, "net.minecraftforge"), "recommended") == 0)
    {
      const gchar *const old_games[] = { "1.2.5", "1.4.2", "1.4.7", "1.5.2" };
      const gchar *const forge[] = { "3.4.9.171", "6.0.1.355", "6.6.2.534", "7.8.1.737" };
      for (guint i = 0; i < G_N_ELEMENTS (forge); ++i)
        if (g_str_equal (game_version, old_games[i]))
          g_hash_table_insert (pack->components, "net.minecraftforge", g_strdup (forge[i]));
    }
  JsonArray *files = mesh_json_require_array (json_object_get_member (root, "files"), "files", error);
  if (!files)
    return NULL;
  for (guint i = 0; i < json_array_get_length (files); ++i)
    {
      JsonObject *file = mesh_json_require_object (json_array_get_element (files, i), "manifest file", error);
      gint64 project_id, file_id;
      if (!file || !mesh_json_require_integer (json_object_get_member (file, "projectID"), "projectID", 1, G_MAXINT64, &project_id, error) ||
          !mesh_json_require_integer (json_object_get_member (file, "fileID"), "fileID", 1, G_MAXINT64, &file_id, error))
        return NULL;
      MeshFlameManifestFile *entry = g_new0 (MeshFlameManifestFile, 1);
      entry->project = g_strdup_printf ("%" G_GINT64_FORMAT, project_id);
      entry->file = g_strdup_printf ("%" G_GINT64_FORMAT, file_id);
      entry->required = json_object_get_boolean_member_with_default (file, "required", TRUE);
      g_ptr_array_add (pack->files, entry);
    }
  return g_steal_pointer (&pack);
}

typedef struct
{
  gchar *archive;
  gchar *project;
  gchar *version;
  gboolean optional;
  gboolean allow_shipped;
  gboolean allow_external;
  gchar *manual_downloads;
} Install;

typedef struct
{
  MeshDownloadItem *item;
  gchar *folder;
} ResolvedFile;

static void
resolved_file_free (gpointer data)
{
  ResolvedFile *file = data;
  if (file)
    {
      mesh_download_item_free (file->item);
      g_free (file->folder);
      g_free (file);
    }
}

static gboolean
official_download (const gchar *host)
{
  g_autofree gchar *lower = host ? g_ascii_strdown (host, -1) : NULL;
  return lower && (g_str_equal (lower, "www.curseforge.com") ||
                   g_str_equal (lower, "forgecdn.net") || g_str_has_suffix (lower, ".forgecdn.net"));
}

static void
free_install (gpointer data)
{
  Install *install = data;
  g_free (install->archive);
  g_free (install->project);
  g_free (install->version);
  g_free (install->manual_downloads);
  g_free (install);
}

static gboolean
install (MeshInstanceTask *task, gpointer data, GCancellable *cancel, GError **error)
{
  const Install *options = data;
  const gchar *stage = mesh_instance_task_options (task)->staging_path;
  g_autofree gchar *archive = NULL;
  if (g_str_has_prefix (options->archive, "https://"))
    {
      archive = g_build_filename (stage, ".curseforge.zip", NULL);
      if (!mesh_pack_download_archive (task, options->archive, archive, cancel, error))
        return FALSE;
    }
  const gchar *source = archive ? archive : options->archive;
  mesh_pack_report_progress (task, C_ ("InstanceImportTask|", "Extracting modpack"), NULL, 0, 0);
  g_autoptr (GBytes) bytes = mesh_zip_read_file (source, "manifest.json", 16 * 1024 * 1024, NULL, error);
  g_autoptr (MeshFlameManifest) pack = bytes ? mesh_flame_manifest_parse (bytes, error) : NULL;
  if (!pack || !mesh_pack_write_profile (task, pack->components, error))
    return FALSE;
  g_autofree gchar *game = g_build_filename (stage, ".minecraft", NULL);
  g_autofree gchar *prefix = g_strconcat (pack->overrides, "/", NULL);
  g_autoptr (GPtrArray) overrides = mesh_zip_extract (source, prefix, game, G_GINT64_CONSTANT (16) << 30, cancel, NULL, NULL, error);
  if (!overrides)
    return FALSE;
  g_autoptr (GPtrArray) untrusted = g_ptr_array_new_with_free_func (g_free);
  if (!options->allow_shipped && !mesh_pack_collect_shipped_mods (game, untrusted, error))
    return FALSE;
  g_autoptr (GPtrArray) resolved = g_ptr_array_new_with_free_func (resolved_file_free);
  g_ptr_array_set_size (resolved, pack->files->len);
  g_autoptr (GArray) blocked = g_array_new (FALSE, FALSE, sizeof (MeshBlockedMod));
  const gchar *downloads = options->manual_downloads && *options->manual_downloads ? options->manual_downloads : g_get_user_special_dir (G_USER_DIRECTORY_DOWNLOAD);
  g_autofree gchar *default_downloads = downloads ? NULL : g_build_filename (g_get_home_dir (), "Downloads", NULL);
  if (!downloads)
    downloads = default_downloads;
  guint count = 0;
  const gchar *resolving = C_ ("Flame::FileResolvingTask|", "Resolving mod IDs...");
  if (pack->files->len)
    mesh_pack_report_progress (task, resolving, NULL, 0, 0);
  for (guint i = 0; i < pack->files->len; ++i)
    {
      const MeshFlameManifestFile *file = pack->files->pdata[i];
      if (!file->required && !options->optional)
        continue;
      g_autofree gchar *folder = NULL;
      MeshDownloadItem *item = mesh_flame_resolve_file (file, &folder, cancel, error);
      if (!item)
        return FALSE;
      ResolvedFile *resolved_file = g_new (ResolvedFile, 1);
      *resolved_file = (ResolvedFile){ .item = item, .folder = g_steal_pointer (&folder) };
      resolved->pdata[i] = resolved_file;
      ++count;
      MeshModOrigin *origin = item->origin;
      if (!mesh_meta_valid_segment (origin->filename))
        {
          g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_FILENAME, "Invalid CurseForge filename");
          return FALSE;
        }
      if (item->browser_download_only)
        {
          g_autofree gchar *path = g_build_filename (downloads, origin->filename, NULL);
          if (!g_file_test (path, G_FILE_TEST_IS_REGULAR))
            {
              MeshBlockedMod row = { origin->filename, file->project, file->file };
              g_array_append_val (blocked, row);
            }
        }
      else if (!options->allow_external && origin->download_url)
        {
          g_autoptr (GUri) uri = g_uri_parse (origin->download_url, G_URI_FLAGS_PARSE_RELAXED, NULL);
          const gchar *host = uri ? g_uri_get_host (uri) : NULL;
          if (host && g_strcmp0 (g_uri_get_scheme (uri), "https") == 0 && !g_uri_get_userinfo (uri) && !official_download (host))
            g_ptr_array_add (untrusted, g_strdup_printf ("%s (%s)", origin->filename, host));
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
  if (blocked->len)
    {
      MeshPackPrompt prompt = { .blocked = (const MeshBlockedMod *) blocked->data, .blocked_count = blocked->len, .downloads = downloads };
      if (!mesh_pack_prompt (task, &prompt, cancel, error))
        return FALSE;
    }
  g_autoptr (GHashTable) seen = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, NULL);
  g_autoptr (GHashTable) indexes = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, g_object_unref);
  guint completed = 0;
  const gchar *downloading = C_ ("InstanceImportTask|", "Downloading CurseForge files");
  if (count)
    mesh_pack_report_files (task, downloading, 0, count);
  for (guint i = 0; i < pack->files->len; ++i)
    {
      const MeshFlameManifestFile *file = pack->files->pdata[i];
      ResolvedFile *loaded = resolved->pdata[i];
      if (!loaded)
        continue;
      MeshDownloadItem *entry = loaded->item;
      const gchar *raw_folder = loaded->folder;
      MeshModOrigin *origin = entry->origin;
      g_autofree gchar *folder = g_strcmp0 (raw_folder, ".") == 0 || !raw_folder || !*raw_folder
                                     ? g_strdup ("")
                                     : mesh_pack_contents_normalize (raw_folder);
      if (!folder)
        {
          g_set_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_FILENAME, "Invalid CurseForge target folder: %s", raw_folder);
          return FALSE;
        }
      g_autofree gchar *install_name = file->required ? g_strdup (origin->filename) : g_strconcat (origin->filename, ".disabled", NULL);
      g_autofree gchar *relative = g_build_filename (folder, install_name, NULL);
      g_autofree gchar *path = mesh_fs_path_inside (game, relative);
      if (!path)
        {
          g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_FILENAME, "Invalid CurseForge install path");
          return FALSE;
        }
      g_autofree gchar *directory = g_path_get_dirname (path);
      const MeshNetValidation validation = {
        .algorithm = G_CHECKSUM_SHA1, .expected_digest = origin->sha1, .require_exact_size = origin->file_size > 0, .maximum_size = origin->file_size > 0 ? (guint64) origin->file_size : 0
      };
      if (!g_hash_table_add (seen, g_utf8_casefold (relative, -1)))
        {
          g_set_error (error, G_IO_ERROR, G_IO_ERROR_EXISTS, "Several CurseForge files use the name %s", origin->filename);
          return FALSE;
        }
      if (entry->browser_download_only)
        {
          g_autofree gchar *manual = g_build_filename (downloads, origin->filename, NULL);
          if (!g_file_test (manual, G_FILE_TEST_IS_REGULAR))
            {
              g_set_error (error, G_IO_ERROR, G_IO_ERROR_NOT_SUPPORTED, "Manual download required for %s (%s)", origin->filename, origin->download_url);
              return FALSE;
            }
          g_autofree gchar *digest = NULL;
          guint64 size;
          if (!mesh_pack_hash_file (manual, cancel, &digest, NULL, &size, error))
            return FALSE;
          if ((origin->sha1 && *origin->sha1 && g_ascii_strcasecmp (origin->sha1, digest) != 0) ||
              (origin->file_size > 0 && size != (guint64) origin->file_size))
            {
              g_set_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "Manual download does not match %s", origin->filename);
              return FALSE;
            }
          if (!mesh_fs_ensure_parent (path, error))
            return FALSE;
          g_autoptr (GFile) input = g_file_new_for_path (manual);
          g_autoptr (GFile) output = g_file_new_for_path (path);
          if (!g_file_copy (input, output, G_FILE_COPY_OVERWRITE, cancel, NULL, NULL, error))
            return FALSE;
        }
      else
        {
          g_autoptr (GUri) uri = origin->download_url ? g_uri_parse (origin->download_url, G_URI_FLAGS_PARSE_RELAXED, NULL) : NULL;
          const gchar *host = uri ? g_uri_get_host (uri) : NULL;
          if (!host || !*host || g_strcmp0 (g_uri_get_scheme (uri), "https") != 0 || g_uri_get_userinfo (uri))
            {
              g_set_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "Invalid CurseForge download for %s", origin->filename);
              return FALSE;
            }
          if (!options->allow_external && !approved && !official_download (host))
            {
              g_set_error (error, G_IO_ERROR, G_IO_ERROR_PERMISSION_DENIED, "%s downloads from an unapproved host: %s", origin->filename, host);
              return FALSE;
            }
          if (!mesh_pack_download_tracked (task, origin->filename, origin->download_url, NULL, path, &validation, cancel, error))
            return FALSE;
        }
      MeshModMetadataIndex *index = g_hash_table_lookup (indexes, directory);
      if (!index)
        {
          index = mesh_mod_metadata_index_new (directory);
          if (!mesh_mod_metadata_index_load (index, error))
            {
              g_object_unref (index);
              return FALSE;
            }
          g_hash_table_insert (indexes, g_steal_pointer (&directory), index);
        }
      if (!mesh_mod_metadata_index_put (index, origin, error))
        return FALSE;
      mesh_pack_report_files (task, downloading, ++completed, count);
    }
  g_autofree gchar *game_jars = g_build_filename (game, "jarmods", NULL);
  if (g_file_test (game_jars, G_FILE_TEST_IS_DIR))
    {
      g_autoptr (GPtrArray) jars = mesh_zip_collect_files (game_jars, NULL, NULL, error);
      g_autoptr (MeshPackProfile) profile = mesh_pack_profile_new (stage, NULL, NULL);
      g_autofree gchar *destination = g_build_filename (stage, "jarmods", NULL);
      if (!jars || !mesh_pack_profile_reload (profile, error))
        return FALSE;
      for (guint i = 0; i < jars->len; ++i)
        {
          g_autofree gchar *source_jar = g_build_filename (game_jars, jars->pdata[i], NULL);
          if (!mesh_pack_profile_install_jar (profile, source_jar, destination, FALSE, error))
            return FALSE;
        }
      if (!mesh_fs_remove (game_jars, error))
        return FALSE;
    }
  return (!archive || mesh_fs_remove (archive, error)) &&
         mesh_pack_record_source (task, "curseforge", options->project, pack->name, options->version, pack->version, options->archive, error) &&
         mesh_pack_record_contents (task, error);
}

MeshInstanceTask *
mesh_flame_pack_install_new (const gchar *archive, const gchar *project_id, const gchar *version_id, gboolean include_optional, gboolean allow_shipped, gboolean allow_external, const gchar *manual_downloads)
{
  Install *options = g_new0 (Install, 1);
  options->archive = g_strdup (archive);
  options->project = g_strdup (project_id);
  options->version = g_strdup (version_id);
  options->optional = include_optional;
  options->allow_shipped = allow_shipped;
  options->allow_external = allow_external;
  options->manual_downloads = g_strdup (manual_downloads);
  return mesh_pack_install_task_new (install, options, free_install);
}
