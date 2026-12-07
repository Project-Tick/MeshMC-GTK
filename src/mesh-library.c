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

#include "mesh-library.h"
#include "mesh-config.h"

#include "mesh-json-format.h"
#include "mesh-json.h"
#include "mesh-rule.h"

struct _MeshLibrary
{
  grefcount refs;
  MeshGradleSpecifier *coordinate;
  JsonObject *document;
  GArray *rules;
  GPtrArray *extract_excludes;
  GHashTable *natives;
  GHashTable *classifiers;
  MeshMojangDownloadInfo *artifact;
  gboolean has_downloads;
  gboolean has_natives;
};

static const gchar *
string_field (JsonObject *object, const gchar *key)
{
  return mesh_json_require_string (json_object_get_member (object, key), key, NULL);
}

static gboolean
read_downloads (MeshLibrary *library, JsonObject *object, GError **error)
{
  JsonNode *node = json_object_get_member (object, "downloads");
  if (!node)
    return TRUE;
  library->has_downloads = TRUE;
  JsonObject *downloads = mesh_json_require_object (node, "downloads", error);
  if (!downloads)
    return FALSE;
  node = json_object_get_member (downloads, "artifact");
  if (node)
    {
      JsonObject *item = mesh_json_require_object (node, "artifact", error);
      library->artifact = item ? mesh_mojang_download_read (item, error) : NULL;
      if (!library->artifact)
        return FALSE;
    }
  node = json_object_get_member (downloads, "classifiers");
  if (!node)
    return TRUE;
  JsonObject *classifiers = mesh_json_require_object (node, "classifiers", error);
  if (!classifiers)
    return FALSE;
  JsonObjectIter iter;
  const gchar *key;
  json_object_iter_init (&iter, classifiers);
  while (json_object_iter_next (&iter, &key, &node))
    {
      JsonObject *item = mesh_json_require_object (node, key, error);
      MeshMojangDownloadInfo *info = item ? mesh_mojang_download_read (item, error) : NULL;
      if (!info)
        return FALSE;
      g_hash_table_insert (library->classifiers, g_strdup (key), info);
    }
  return TRUE;
}

static gboolean
read_natives (MeshLibrary *library, JsonObject *object, GError **error)
{
  JsonNode *node = json_object_get_member (object, "natives");
  if (!node)
    return TRUE;
  JsonObject *natives = mesh_json_require_object (node, "natives", error);
  if (!natives)
    return FALSE;
  library->has_natives = json_object_get_size (natives) != 0;
  JsonObjectIter iter;
  const gchar *name;
  json_object_iter_init (&iter, natives);
  while (json_object_iter_next (&iter, &name, &node))
    {
      MeshOpSys system = mesh_os_from_string (name);
      const gchar *classifier = mesh_json_require_string (node, name, NULL);
      if (system != MESH_OS_OTHER && mesh_meta_valid_segment (classifier))
        g_hash_table_insert (library->natives, GINT_TO_POINTER (system), g_strdup (classifier));
    }
  return TRUE;
}

static gboolean
read_excludes (MeshLibrary *library, JsonObject *object, GError **error)
{
  JsonNode *node = json_object_get_member (object, "extract");
  if (!node)
    return TRUE;
  JsonObject *extract = mesh_json_require_object (node, "extract", error);
  JsonArray *exclude = extract ? mesh_json_require_array (json_object_get_member (extract, "exclude"), "exclude", error) : NULL;
  if (!exclude)
    return FALSE;
  for (guint i = 0; i < json_array_get_length (exclude); ++i)
    {
      const gchar *path = mesh_json_require_string (json_array_get_element (exclude, i), "exclude", error);
      if (!path)
        return FALSE;
      g_ptr_array_add (library->extract_excludes, g_strdup (path));
    }
  return TRUE;
}

MeshLibrary *
mesh_library_read (JsonObject *object, GPtrArray *warnings, GError **error)
{
  const gchar *name = mesh_json_require_string (json_object_get_member (object, "name"), "Library name", error);
  if (!name)
    return NULL;
  const gchar *const fields[] = { "url", "MMC-hint", "MMC-absulute_url", "MMC-absoluteUrl", "MMC-displayname", "MMC-filename", NULL };
  for (guint i = 0; fields[i]; ++i)
    {
      JsonNode *node = json_object_get_member (object, fields[i]);
      if (node && !mesh_json_require_string (node, fields[i], error))
        return NULL;
    }
  const gchar *filename = string_field (object, "MMC-filename");
  if (filename && *filename && !mesh_meta_valid_segment (filename))
    {
      g_set_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "Invalid library filename: %s", filename);
      return NULL;
    }
  g_autoptr (MeshLibrary) library = g_new0 (MeshLibrary, 1);
  g_ref_count_init (&library->refs);
  library->coordinate = mesh_gradle_specifier_new (name);
  library->document = json_object_ref (object);
  library->extract_excludes = g_ptr_array_new_with_free_func (g_free);
  library->natives = g_hash_table_new_full (g_direct_hash, g_direct_equal, NULL, g_free);
  library->classifiers = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, (GDestroyNotify) mesh_mojang_download_free);
  library->rules = mesh_library_rules_read (object, error);
  if (!library->rules || !read_excludes (library, object, error) || !read_natives (library, object, error) ||
      !read_downloads (library, object, error))
    return NULL;
  if (warnings && !mesh_gradle_specifier_valid (library->coordinate))
    g_ptr_array_add (warnings, g_strdup_printf ("Library name is invalid: %s", name));
  return g_steal_pointer (&library);
}

MeshLibrary *
mesh_library_ref (MeshLibrary *library)
{
  g_ref_count_inc (&library->refs);
  return library;
}

void
mesh_library_unref (MeshLibrary *library)
{
  if (!g_ref_count_dec (&library->refs))
    return;
  mesh_gradle_specifier_free (library->coordinate);
  json_object_unref (library->document);
  g_clear_pointer (&library->rules, g_array_unref);
  g_ptr_array_unref (library->extract_excludes);
  g_hash_table_unref (library->natives);
  g_hash_table_unref (library->classifiers);
  g_clear_pointer (&library->artifact, mesh_mojang_download_free);
  g_free (library);
}

const MeshGradleSpecifier *
mesh_library_coordinate (const MeshLibrary *library)
{
  return library->coordinate;
}

const GPtrArray *
mesh_library_extract_excludes (const MeshLibrary *library)
{
  return library->extract_excludes;
}

static const gchar *
native_classifier (const MeshLibrary *library, MeshOpSys system)
{
  const gchar *classifier = g_hash_table_lookup (library->natives, GINT_TO_POINTER (system));
  if (classifier || !library->has_natives || system == MESH_OS_OTHER)
    return classifier;

  MeshOpSys family = mesh_os_family (system);
  classifier = g_hash_table_lookup (library->natives, GINT_TO_POINTER (family));
  if (!classifier)
    return NULL;
  /* Some manifests declare a generic native mapping but list extra architectures in classifiers. */
  g_autofree gchar *specific = g_strconcat ("natives-", mesh_os_to_string (system), NULL);
  gpointer match = NULL;
  if (g_hash_table_lookup_extended (library->classifiers, specific, &match, NULL) ||
      (system == MESH_OS_MACOS_ARM64 &&
       g_hash_table_lookup_extended (library->classifiers, "natives-macos-arm64", &match, NULL)))
    return match;
  /* Older Intel native archives can contain both variants or use a bitness template. */
  return mesh_os_architecture (system) == MESH_ARCH_X86 ? classifier : NULL;
}

gchar *
mesh_library_display_name (const MeshLibrary *library, MeshOpSys system)
{
  const gchar *display = string_field (library->document, "MMC-displayname");
  if (display && *display)
    return g_strdup (display);
  g_autofree gchar *path = mesh_gradle_specifier_path (library->coordinate, native_classifier (library, system),
                                                       string_field (library->document, "MMC-filename"));
  return path ? g_path_get_basename (path) : NULL;
}

gboolean
mesh_library_is_active (const MeshLibrary *library, MeshOpSys system)
{
  return mesh_gradle_specifier_valid (library->coordinate) &&
         (!mesh_library_is_native (library) || native_classifier (library, system)) &&
         mesh_library_rules_allow (library->rules, library->coordinate, system);
}

gboolean
mesh_library_is_native (const MeshLibrary *library)
{
  return library->has_natives;
}

gboolean
mesh_library_is_local (const MeshLibrary *library)
{
  return g_strcmp0 (string_field (library->document, "MMC-hint"), "local") == 0;
}

gboolean
mesh_library_is_always_stale (const MeshLibrary *library)
{
  return g_strcmp0 (string_field (library->document, "MMC-hint"), "always-stale") == 0;
}

static gchar *
replace_arch (const gchar *value, const gchar *bits)
{
  if (!value || !bits)
    return g_strdup (value);
  g_auto (GStrv) parts = g_strsplit (value, "${arch}", -1);
  return g_strjoinv (bits, parts);
}

static gchar *
legacy_uri (const MeshLibrary *library, const gchar *path, const gchar *bits)
{
  const gchar *absolute = string_field (library->document, "MMC-absoluteUrl");
  if (!absolute)
    absolute = string_field (library->document, "MMC-absulute_url");
  if (absolute && *absolute)
    return replace_arch (absolute, bits);
  const gchar *repository = string_field (library->document, "url");
  if (!repository || !*repository)
    repository = mesh_build_config.library_base;
  g_autofree gchar *encoded_path = g_uri_escape_string (path, "/", FALSE);
  return g_strconcat (repository, g_str_has_suffix (repository, "/") ? "" : "/", encoded_path, NULL);
}

static void
library_file_free (gpointer data)
{
  MeshLibraryFile *file = data;
  g_free ((gchar *) file->repository_path);
  g_free ((gchar *) file->path);
  g_free ((gchar *) file->uri);
  g_free ((gchar *) file->sha1);
  g_free (file);
}

static void
add_file (GPtrArray *files, const MeshLibrary *library, const gchar *classifier, guint bits, const gchar *library_directory, const gchar *override_directory)
{
  const gchar *bit_text = bits == 32 ? "32" : bits == 64 ? "64"
                                                         : NULL;
  g_autofree gchar *selected = replace_arch (classifier, bit_text);
  g_autofree gchar *filename = replace_arch (string_field (library->document, "MMC-filename"), bit_text);
  g_autofree gchar *relative = mesh_gradle_specifier_path (library->coordinate, selected, filename);
  if (!relative)
    return;

  MeshLibraryFile *file = g_new0 (MeshLibraryFile, 1);
  file->repository_path = g_steal_pointer (&relative);
  file->architecture_bits = bits;
  file->size = -1;
  if (mesh_library_is_local (library) && override_directory && *override_directory)
    {
      g_autofree gchar *basename = g_path_get_basename (file->repository_path);
      file->path = g_canonicalize_filename (basename, override_directory);
    }
  else
    file->path = g_canonicalize_filename (file->repository_path, library_directory);

  if (!mesh_library_is_local (library))
    {
      if (library->has_downloads)
        {
          const MeshMojangDownloadInfo *download = selected ? g_hash_table_lookup (library->classifiers, selected) : library->artifact;
          if (download)
            {
              file->uri = g_strdup (mesh_mojang_download_uri (download));
              file->sha1 = g_strdup (mesh_mojang_download_sha1 (download));
              file->size = mesh_mojang_download_size (download);
            }
        }
      else
        file->uri = legacy_uri (library, file->repository_path, bit_text);
    }
  g_ptr_array_add (files, file);
}

GPtrArray *
mesh_library_files (const MeshLibrary *library, MeshOpSys system, const gchar *library_directory, const gchar *override_directory)
{
  GPtrArray *files = g_ptr_array_new_with_free_func (library_file_free);
  if (!mesh_library_is_active (library, system))
    return files;

  g_autofree gchar *base = g_canonicalize_filename (library_directory && *library_directory ? library_directory : "libraries", NULL);
  g_autofree gchar *local = override_directory && *override_directory ? g_canonicalize_filename (override_directory, NULL) : NULL;
  const gchar *classifier = native_classifier (library, system);
  const gchar *filename = string_field (library->document, "MMC-filename");
  if (classifier && (strstr (classifier, "${arch}") || (filename && strstr (filename, "${arch}"))))
    {
      add_file (files, library, classifier, 32, base, local);
      add_file (files, library, classifier, 64, base, local);
    }
  else
    add_file (files, library, classifier, 0, base, local);
  return files;
}

#ifdef MESH_MINECRAFT_HTTP
void
mesh_library_queue_downloads (const MeshLibrary *library, MeshOpSys system, guint java_bits, const gchar *library_directory, const gchar *override_directory, SoupSession *session, MeshHttpCache *cache, GPtrArray *actions, GPtrArray *missing_files)
{
  const gchar *cache_base = cache ? mesh_http_cache_base_path (cache, "libraries") : NULL;
  if (!library_directory || !*library_directory)
    library_directory = cache_base;
  g_autofree gchar *cache_root = cache_base ? g_canonicalize_filename (cache_base, NULL) : NULL;
  g_autofree gchar *library_root = g_canonicalize_filename (library_directory ? library_directory : "libraries", NULL);
  const gboolean use_cache = cache_root && g_str_equal (library_root, cache_root);
  const gboolean accept_local = mesh_library_is_always_stale (library);
  const gboolean local = mesh_library_is_local (library);
  g_autoptr (GPtrArray) files = mesh_library_files (library, system, library_root, override_directory);
  for (guint i = 0; i < files->len; ++i)
    {
      const MeshLibraryFile *file = files->pdata[i];
      if (file->architecture_bits && file->architecture_bits != java_bits)
        continue;
      if (local || !file->uri || !*file->uri)
        {
          if (!g_file_test (file->path, G_FILE_TEST_IS_REGULAR))
            g_ptr_array_add (missing_files, g_strdup (file->path));
          continue;
        }
      g_autoptr (MeshCacheEntry) entry = use_cache ? mesh_http_cache_resolve (cache, "libraries", file->repository_path, NULL) : NULL;
      if (entry && accept_local)
        mesh_cache_entry_set_stale (entry, TRUE);
      if (entry && !mesh_cache_entry_is_stale (entry))
        continue;
      const gchar *digest = file->sha1 && *file->sha1 ? file->sha1 : NULL;
      MeshDownloadOptions options = {
        .uri = file->uri,
        .destination = file->path,
        .cache = use_cache ? cache : NULL,
        .entry = entry,
        .flags = accept_local ? MESH_DOWNLOAD_ACCEPT_LOCAL : MESH_DOWNLOAD_DEFAULT,
        .validation = {
            /* The checksum identifies the exact archive even when metadata overstates its size. */
            .require_exact_size = file->size >= 0 && !digest,
            .has_maximum_size = file->size >= 0,
            .maximum_size = file->size >= 0 ? (guint64) file->size : 0,
            .algorithm = G_CHECKSUM_SHA1,
            .expected_digest = digest,
        },
      };
      g_ptr_array_add (actions, mesh_download_new (session, &options));
    }
}
#endif
