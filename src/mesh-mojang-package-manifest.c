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

#include "mesh-mojang-package-manifest.h"

#include "mesh-json.h"

struct _MeshMojangPackage
{
  GHashTable *directories;
  GHashTable *files;
  GHashTable *links;
};

static void
source_free (MeshMojangFileSource *source)
{
  if (!source)
    return;
  g_free ((gchar *) source->uri);
  g_free ((gchar *) source->sha1);
  g_free (source);
}

static void
file_free (gpointer data)
{
  MeshMojangPackageFile *file = data;
  g_free ((gchar *) file->sha1);
  source_free ((MeshMojangFileSource *) file->raw);
  source_free ((MeshMojangFileSource *) file->lzma);
  g_free (file);
}

MeshMojangPackage *
mesh_mojang_package_new (void)
{
  MeshMojangPackage *package = g_new (MeshMojangPackage, 1);
  package->directories = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, NULL);
  package->files = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, file_free);
  package->links = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, g_free);
  return package;
}

void
mesh_mojang_package_free (MeshMojangPackage *package)
{
  g_hash_table_unref (package->directories);
  g_hash_table_unref (package->files);
  g_hash_table_unref (package->links);
  g_free (package);
}

GHashTable *
mesh_mojang_package_directories (const MeshMojangPackage *package)
{
  return package->directories;
}

GHashTable *
mesh_mojang_package_files (const MeshMojangPackage *package)
{
  return package->files;
}

GHashTable *
mesh_mojang_package_links (const MeshMojangPackage *package)
{
  return package->links;
}

static gboolean
invalid_path (GError **error, const gchar *problem, const gchar *name)
{
  g_set_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "%s: %s", problem, name);
  return FALSE;
}

static gboolean
valid_part (const gchar *part)
{
  for (const gchar *p = part; *p; ++p)
    if ((guchar) *p < 0x20 || *p == 0x7f)
      return FALSE;
#ifdef G_OS_WIN32
  const gsize length = strlen (part);
  if (part[length - 1] == '.' || part[length - 1] == ' ' || strpbrk (part, "<>\"|?*"))
    return FALSE;
  g_autofree gchar *name = g_ascii_strup (part, strcspn (part, "."));
  if (g_str_equal (name, "CON") || g_str_equal (name, "PRN") || g_str_equal (name, "AUX") ||
      g_str_equal (name, "NUL") || (strlen (name) == 4 && g_ascii_isdigit (name[3]) && (g_str_has_prefix (name, "COM") || g_str_has_prefix (name, "LPT"))))
    return FALSE;
#endif
  return TRUE;
}

static gboolean
relative_parts (const gchar *path, gboolean link, guint start_depth, GString *normalized)
{
  if (!*path || g_path_is_absolute (path) || strpbrk (path, "\\:") || !g_utf8_validate (path, -1, NULL))
    return FALSE;
  g_auto (GStrv) parts = g_strsplit (path, "/", -1);
  guint depth = start_depth;
  for (guint i = 0; parts[i]; ++i)
    {
      const gchar *part = parts[i];
      if (!*part || g_str_equal (part, "."))
        continue;
      if (g_str_equal (part, ".."))
        {
          if (!link || !depth)
            return FALSE;
          --depth;
          continue;
        }
      if (!valid_part (part))
        return FALSE;
      ++depth;
      if (normalized)
        {
          if (normalized->len)
            g_string_append_c (normalized, '/');
          g_string_append (normalized, part);
        }
    }
  return link || depth > 0;
}

static guint
path_depth (const gchar *path)
{
  guint depth = *path != '\0';
  for (; *path; ++path)
    if (*path == '/')
      ++depth;
  return depth;
}

static void
add_directories (MeshMojangPackage *package, const gchar *path, gboolean include_leaf)
{
  g_autofree gchar *prefix = g_strdup (path);
  if (*prefix && !include_leaf)
    {
      gchar *slash = strrchr (prefix, '/');
      if (slash)
        *slash = '\0';
      else
        *prefix = '\0';
    }
  for (;;)
    {
      if (g_hash_table_contains (package->directories, prefix))
        return;
      g_hash_table_add (package->directories, g_strdup (prefix));
      if (!*prefix)
        return;
      gchar *slash = strrchr (prefix, '/');
      if (slash)
        *slash = '\0';
      else
        *prefix = '\0';
    }
}

static MeshMojangFileSource *
read_source (JsonNode *node, MeshMojangCompression compression, GError **error)
{
  JsonObject *object = mesh_json_require_object (node, "Mojang file source", error);
  if (!object)
    return NULL;
  const gchar *hash = mesh_json_require_string (json_object_get_member (object, "sha1"), "sha1", error);
  if (!hash)
    return NULL;
  if (strlen (hash) != 40 || strspn (hash, "0123456789abcdefABCDEF") != 40)
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "Invalid Mojang file SHA-1");
      return NULL;
    }
  const gchar *uri = mesh_json_require_string (json_object_get_member (object, "url"), "url", error);
  if (!uri)
    return NULL;
  if (!*uri)
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "Empty Mojang file URL");
      return NULL;
    }
  gint64 size;
  if (!mesh_json_require_integer (json_object_get_member (object, "size"), "size", 0, G_MAXINT64, &size, error))
    return NULL;
  MeshMojangFileSource *source = g_new (MeshMojangFileSource, 1);
  *source = (MeshMojangFileSource){ compression, g_strdup (uri), g_ascii_strdown (hash, -1), size };
  return source;
}

static MeshMojangPackageFile *
read_file (JsonObject *object, GError **error)
{
  JsonObject *downloads = mesh_json_require_object (json_object_get_member (object, "downloads"), "downloads", error);
  if (!downloads)
    return NULL;
  gboolean executable = FALSE;
  JsonNode *flag = json_object_get_member (object, "executable");
  if (flag && !mesh_json_require_boolean (flag, "executable", &executable, error))
    return NULL;
  MeshMojangFileSource *raw = read_source (json_object_get_member (downloads, "raw"), MESH_MOJANG_RAW, error);
  if (!raw)
    return NULL;
  JsonNode *lzma_node = json_object_get_member (downloads, "lzma");
  MeshMojangFileSource *lzma = lzma_node ? read_source (lzma_node, MESH_MOJANG_LZMA, error) : NULL;
  if (lzma_node && !lzma)
    {
      source_free (raw);
      return NULL;
    }
  MeshMojangPackageFile *file = g_new (MeshMojangPackageFile, 1);
  *file = (MeshMojangPackageFile){ g_strdup (raw->sha1), raw->size, executable, raw, lzma };
  return file;
}

static gboolean
read_entries (MeshMojangPackage *package, JsonObject *entries, GError **error)
{
  g_autoptr (GHashTable) seen = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, NULL);
  JsonObjectIter iter;
  const gchar *name;
  JsonNode *node;
  json_object_iter_init (&iter, entries);
  while (json_object_iter_next (&iter, &name, &node))
    {
      g_autoptr (GString) normalized = g_string_new (NULL);
      if (!relative_parts (name, FALSE, 0, normalized))
        return invalid_path (error, "Invalid Mojang manifest path", name);
      const gchar *path = normalized->str;
#ifdef G_OS_WIN32
      g_autofree gchar *key = g_utf8_casefold (path, -1);
#else
      g_autofree gchar *key = g_strdup (path);
#endif
      if (g_hash_table_contains (seen, key))
        return invalid_path (error, "Duplicate Mojang manifest path", name);

      JsonObject *entry = mesh_json_require_object (node, name, error);
      if (!entry)
        return FALSE;
      const gchar *type = mesh_json_require_string (json_object_get_member (entry, "type"), "type", error);
      if (!type)
        return FALSE;
      const gboolean directory = g_str_equal (type, "directory");
      g_hash_table_insert (seen, g_steal_pointer (&key), GINT_TO_POINTER (directory ? 1 : 2));
      add_directories (package, path, directory);
      if (g_str_equal (type, "file"))
        {
          MeshMojangPackageFile *file = read_file (entry, error);
          if (!file)
            return FALSE;
          g_hash_table_insert (package->files, g_strdup (path), file);
        }
      else if (g_str_equal (type, "link"))
        {
          const gchar *target = mesh_json_require_string (json_object_get_member (entry, "target"), "target", error);
          if (!target)
            return FALSE;
          if (!relative_parts (target, TRUE, path_depth (path) - 1, NULL))
            return invalid_path (error, "Mojang manifest link escapes the package or has an invalid target", name);
          g_hash_table_insert (package->links, g_strdup (path), g_strdup (target));
        }
      else if (!g_str_equal (type, "directory"))
        return invalid_path (error, "Unknown Mojang manifest entry type", type);
    }

  GHashTableIter directories;
  gpointer path;
  g_hash_table_iter_init (&directories, package->directories);
  while (g_hash_table_iter_next (&directories, &path, NULL))
    {
#ifdef G_OS_WIN32
      g_autofree gchar *key = g_utf8_casefold (path, -1);
#else
      const gchar *key = path;
#endif
      if (GPOINTER_TO_INT (g_hash_table_lookup (seen, key)) == 2)
        return invalid_path (error, "Mojang manifest entry also serves as a directory", path);
    }
  return TRUE;
}

MeshMojangPackage *
mesh_mojang_package_parse (GBytes *contents, GError **error)
{
  g_autoptr (JsonNode) node = mesh_json_parse (contents, TRUE, error);
  if (!node)
    return NULL;
  JsonObject *object = mesh_json_require_object (node, "Mojang package manifest", error);
  if (!object)
    return NULL;
  JsonObject *entries = mesh_json_require_object (json_object_get_member (object, "files"), "files", error);
  if (!entries)
    return NULL;
  g_autoptr (MeshMojangPackage) package = mesh_mojang_package_new ();
  add_directories (package, "", TRUE);
  return read_entries (package, entries, error) ? g_steal_pointer (&package) : NULL;
}

MeshMojangPackage *
mesh_mojang_package_read (const gchar *path, GError **error)
{
  g_autoptr (GFile) file = g_file_new_for_path (path);
  g_autoptr (GBytes) bytes = mesh_fs_read_limited (file, 32 * 1024 * 1024, NULL, error);
  return bytes ? mesh_mojang_package_parse (bytes, error) : NULL;
}

static MeshMojangPackageFile *
inspect_file (GFile *file, GFileInfo *info, GCancellable *cancellable, GError **error)
{
  g_autoptr (GFileInputStream) stream = g_file_read (file, cancellable, error);
  if (!stream)
    return NULL;
  g_autoptr (GChecksum) hash = g_checksum_new (G_CHECKSUM_SHA1);
  guint8 buffer[64 * 1024];
  gssize length;
  guint64 size = 0;
  while ((length = g_input_stream_read (G_INPUT_STREAM (stream), buffer, sizeof buffer, cancellable, error)) > 0)
    {
      g_checksum_update (hash, buffer, length);
      size += length;
    }
  if (length < 0)
    return NULL;
  MeshMojangPackageFile *entry = g_new0 (MeshMojangPackageFile, 1);
  entry->sha1 = g_strdup (g_checksum_get_string (hash));
  entry->size = size;
#ifndef G_OS_WIN32
  entry->executable = (g_file_info_get_attribute_uint32 (info, G_FILE_ATTRIBUTE_UNIX_MODE) & 0111) != 0;
#else
  (void) info;
#endif
  return entry;
}

static gboolean
inspect_directory (MeshMojangPackage *package, GFile *directory, const gchar *parent, GCancellable *cancellable, GError **error)
{
  g_autoptr (GFileEnumerator) entries = g_file_enumerate_children (
      directory, "standard::name,standard::type,standard::symlink-target,unix::mode",
      G_FILE_QUERY_INFO_NOFOLLOW_SYMLINKS, cancellable, error);
  if (!entries)
    return FALSE;
  for (;;)
    {
      GFileInfo *info;
      GFile *child;
      if (!g_file_enumerator_iterate (entries, &info, &child, cancellable, error))
        return FALSE;
      if (!info)
        return TRUE;
      const gchar *name = g_file_info_get_name (info);
      g_autofree gchar *path = *parent ? g_strconcat (parent, "/", name, NULL) : g_strdup (name);
      switch (g_file_info_get_file_type (info))
        {
        case G_FILE_TYPE_DIRECTORY:
          g_hash_table_add (package->directories, g_strdup (path));
          if (!inspect_directory (package, child, path, cancellable, error))
            return FALSE;
          break;
        case G_FILE_TYPE_REGULAR:
          {
            MeshMojangPackageFile *file = inspect_file (child, info, cancellable, error);
            if (!file)
              return FALSE;
            g_hash_table_insert (package->files, g_steal_pointer (&path), file);
            break;
          }
        case G_FILE_TYPE_SYMBOLIC_LINK:
          {
            const gchar *target = g_file_info_get_symlink_target (info);
            if (!target)
              return invalid_path (error, "Unreadable Mojang package symlink", path);
            g_hash_table_insert (package->links, g_steal_pointer (&path), g_strdup (target));
            break;
          }
        default:
          return invalid_path (error, "Unsupported object in Mojang package", path);
        }
    }
}

MeshMojangPackage *
mesh_mojang_package_inspect (const gchar *directory, GCancellable *cancellable, GError **error)
{
  g_autoptr (GFile) root = g_file_new_for_path (directory);
  g_autoptr (GFileInfo) info = g_file_query_info (root, G_FILE_ATTRIBUTE_STANDARD_TYPE, G_FILE_QUERY_INFO_NOFOLLOW_SYMLINKS,
                                                  cancellable, error);
  if (!info)
    return NULL;
  if (g_file_info_get_file_type (info) != G_FILE_TYPE_DIRECTORY)
    {
      g_set_error (error, G_IO_ERROR, G_IO_ERROR_NOT_DIRECTORY, "Not a Mojang package directory: %s", directory);
      return NULL;
    }
  g_autoptr (MeshMojangPackage) package = mesh_mojang_package_new ();
  add_directories (package, "", TRUE);
  return inspect_directory (package, root, "", cancellable, error) ? g_steal_pointer (&package) : NULL;
}

static MeshMojangFileSource *
copy_source (const MeshMojangFileSource *source)
{
  if (!source)
    return NULL;
  MeshMojangFileSource *copy = g_new (MeshMojangFileSource, 1);
  *copy = (MeshMojangFileSource){ source->compression, g_strdup (source->uri), g_strdup (source->sha1), source->size };
  return copy;
}

static void
download_free (gpointer data)
{
  MeshMojangPackageDownload *download = data;
  g_free ((gchar *) download->path);
  file_free ((gpointer) download->file);
  g_free (download);
}

static gboolean
add_download (MeshMojangUpdate *update, const gchar *path, const MeshMojangPackageFile *file, GError **error)
{
  if (!file->raw)
    return invalid_path (error, "Missing download source for Mojang package file", path);
  MeshMojangPackageFile *owned = g_new (MeshMojangPackageFile, 1);
  *owned = (MeshMojangPackageFile){ g_strdup (file->sha1), file->size, file->executable, copy_source (file->raw), copy_source (file->lzma) };
  const MeshMojangFileSource *source = owned->lzma && owned->lzma->size < owned->raw->size ? owned->lzma : owned->raw;
  MeshMojangPackageDownload *download = g_new (MeshMojangPackageDownload, 1);
  *download = (MeshMojangPackageDownload){ g_strdup (path), owned, source };
  g_ptr_array_add (update->downloads, download);
  return TRUE;
}

static void
executable_free (gpointer data)
{
  MeshMojangExecutableChange *change = data;
  g_free ((gchar *) change->path);
  g_free (change);
}

void
mesh_mojang_update_free (MeshMojangUpdate *update)
{
  g_ptr_array_unref (update->deletes);
  g_ptr_array_unref (update->remove_directories);
  g_ptr_array_unref (update->create_directories);
  g_ptr_array_unref (update->downloads);
  g_hash_table_unref (update->links);
  g_ptr_array_unref (update->executable_changes);
  g_free (update);
}

static gint
compare_path (gconstpointer left, gconstpointer right)
{
  return strcmp (*(const gchar *const *) left, *(const gchar *const *) right);
}

static gint
compare_folders (gconstpointer left, gconstpointer right, gpointer deepest_first)
{
  const guint a = path_depth (*(const gchar *const *) left);
  const guint b = path_depth (*(const gchar *const *) right);
  if (a == b)
    return compare_path (left, right);
  const gint ascending = a < b ? -1 : 1;
  return GPOINTER_TO_INT (deepest_first) ? -ascending : ascending;
}

static gint
compare_download (gconstpointer left, gconstpointer right)
{
  const MeshMojangPackageDownload *a = *(MeshMojangPackageDownload *const *) left;
  const MeshMojangPackageDownload *b = *(MeshMojangPackageDownload *const *) right;
  return strcmp (a->path, b->path);
}

static gint
compare_mode (gconstpointer left, gconstpointer right)
{
  const MeshMojangExecutableChange *a = *(MeshMojangExecutableChange *const *) left;
  const MeshMojangExecutableChange *b = *(MeshMojangExecutableChange *const *) right;
  return strcmp (a->path, b->path);
}

static void
set_difference (GPtrArray *output, GHashTable *left, GHashTable *right)
{
  GHashTableIter iter;
  gpointer path;
  g_hash_table_iter_init (&iter, left);
  while (g_hash_table_iter_next (&iter, &path, NULL))
    if (!g_hash_table_contains (right, path))
      g_ptr_array_add (output, g_strdup (path));
}

MeshMojangUpdate *
mesh_mojang_update_plan (const MeshMojangPackage *from, const MeshMojangPackage *to, GError **error)
{
  g_autoptr (MeshMojangUpdate) update = g_new0 (MeshMojangUpdate, 1);
  update->deletes = g_ptr_array_new_with_free_func (g_free);
  update->remove_directories = g_ptr_array_new_with_free_func (g_free);
  update->create_directories = g_ptr_array_new_with_free_func (g_free);
  update->downloads = g_ptr_array_new_with_free_func (download_free);
  update->links = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, g_free);
  update->executable_changes = g_ptr_array_new_with_free_func (executable_free);

  GHashTableIter iter;
  gpointer path, value;
  set_difference (update->deletes, from->files, to->files);
  g_hash_table_iter_init (&iter, to->files);
  while (g_hash_table_iter_next (&iter, &path, &value))
    {
      const MeshMojangPackageFile *next = value;
      const MeshMojangPackageFile *previous = g_hash_table_lookup (from->files, path);
      if (!previous || !g_str_equal (previous->sha1, next->sha1) || previous->size != next->size)
        {
          if (!add_download (update, path, next, error))
            return NULL;
          if (previous)
            g_ptr_array_add (update->deletes, g_strdup (path));
        }
      else if (previous->executable != next->executable)
        {
          MeshMojangExecutableChange *change = g_new (MeshMojangExecutableChange, 1);
          *change = (MeshMojangExecutableChange){ g_strdup (path), next->executable };
          g_ptr_array_add (update->executable_changes, change);
        }
    }

  g_hash_table_iter_init (&iter, from->links);
  while (g_hash_table_iter_next (&iter, &path, &value))
    if (g_strcmp0 (value, g_hash_table_lookup (to->links, path)) != 0)
      g_ptr_array_add (update->deletes, g_strdup (path));
  g_hash_table_iter_init (&iter, to->links);
  while (g_hash_table_iter_next (&iter, &path, &value))
    if (g_strcmp0 (value, g_hash_table_lookup (from->links, path)) != 0)
      g_hash_table_insert (update->links, g_strdup (path), g_strdup (value));

  set_difference (update->remove_directories, from->directories, to->directories);
  set_difference (update->create_directories, to->directories, from->directories);
  g_ptr_array_sort (update->deletes, compare_path);
  g_ptr_array_sort (update->downloads, compare_download);
  g_ptr_array_sort (update->executable_changes, compare_mode);
  g_ptr_array_sort_with_data (update->remove_directories, compare_folders, GINT_TO_POINTER (TRUE));
  g_ptr_array_sort_with_data (update->create_directories, compare_folders, GINT_TO_POINTER (FALSE));
  return g_steal_pointer (&update);
}
