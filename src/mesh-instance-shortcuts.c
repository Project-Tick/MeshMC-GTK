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

#include "mesh-instance-shortcuts.h"

#include <glib/gstdio.h>

#include "mesh-json.h"

typedef struct
{
  gchar *name;
  gboolean directory;
} BundleEntry;

static void
bundle_entry_free (gpointer data)
{
  BundleEntry *entry = data;
  g_free (entry->name);
  g_free (entry);
}

static gchar *
registry_path (const gchar *root)
{
  g_autofree gchar *clean = g_path_is_absolute (root) ? mesh_fs_absolute (root) : mesh_fs_combine (".", root);
  g_autofree gchar *sum = g_compute_checksum_for_string (G_CHECKSUM_SHA256, clean, -1);
  g_autofree gchar *name = g_strconcat (sum, ".json", NULL);
  return g_build_filename ("instance-shortcuts", name, NULL);
}

static JsonObject *
read_registry (const gchar *path)
{
  g_autoptr (JsonNode) node = mesh_json_read (path, TRUE, NULL);
  if (node && JSON_NODE_HOLDS_OBJECT (node))
    return json_object_ref (json_node_get_object (node));
  return json_object_new ();
}

static GFileType
file_type (GFile *file)
{
  return g_file_query_file_type (file, G_FILE_QUERY_INFO_NOFOLLOW_SYMLINKS, NULL);
}

static GChecksum *
hash_file (GFile *file)
{
  if (file_type (file) != G_FILE_TYPE_REGULAR)
    return NULL;
  g_autoptr (GFileInputStream) stream = g_file_read (file, NULL, NULL);
  if (!stream)
    return NULL;
  g_autoptr (GChecksum) checksum = g_checksum_new (G_CHECKSUM_SHA256);
  guint8 buffer[64 * 1024];
  gssize count;
  while ((count = g_input_stream_read (G_INPUT_STREAM (stream), buffer, sizeof (buffer), NULL, NULL)) > 0)
    g_checksum_update (checksum, buffer, count);
  return count == 0 ? g_steal_pointer (&checksum) : NULL;
}

static gboolean
collect_bundle (GFile *root, GFile *folder, GPtrArray *entries)
{
  const GFileQueryInfoFlags flags = G_FILE_QUERY_INFO_NOFOLLOW_SYMLINKS;
  g_autoptr (GFileEnumerator) iterator = g_file_enumerate_children (
      folder, "standard::name,standard::type", flags, NULL, NULL);
  if (!iterator)
    return FALSE;
  for (;;)
    {
      GFile *child;
      GFileInfo *info;
      if (!g_file_enumerator_iterate (iterator, &info, &child, NULL, NULL))
        return FALSE;
      if (!child)
        return TRUE;
      const GFileType type = g_file_info_get_file_type (info);
      if (type != G_FILE_TYPE_DIRECTORY && type != G_FILE_TYPE_REGULAR)
        return FALSE;

      BundleEntry *entry = g_new (BundleEntry, 1);
      entry->name = g_file_get_relative_path (root, child);
      entry->directory = type == G_FILE_TYPE_DIRECTORY;
      g_ptr_array_add (entries, entry);
      if (entry->directory && !collect_bundle (root, child, entries))
        return FALSE;
    }
}

static gint
compare_bundle_entries (gconstpointer a, gconstpointer b)
{
  const BundleEntry *left = *(BundleEntry *const *) a;
  const BundleEntry *right = *(BundleEntry *const *) b;
  g_autofree gunichar2 *lhs = g_utf8_to_utf16 (left->name, -1, NULL, NULL, NULL);
  g_autofree gunichar2 *rhs = g_utf8_to_utf16 (right->name, -1, NULL, NULL, NULL);
  if (!lhs || !rhs)
    return g_strcmp0 (left->name, right->name);
  gsize i = 0;
  while (lhs[i] && lhs[i] == rhs[i])
    ++i;
  return (gint) lhs[i] - (gint) rhs[i];
}

static gchar *
fingerprint (const gchar *path)
{
  g_autoptr (GFile) file = g_file_new_for_path (path);
  const GFileType type = file_type (file);
  if (type == G_FILE_TYPE_REGULAR)
    {
      g_autoptr (GChecksum) checksum = hash_file (file);
      return checksum ? g_strdup (g_checksum_get_string (checksum)) : NULL;
    }
  g_autofree gchar *folded = g_ascii_strdown (path, -1);
  if (type != G_FILE_TYPE_DIRECTORY || !g_str_has_suffix (folded, ".app"))
    return NULL;

  g_autoptr (GPtrArray) files = g_ptr_array_new_with_free_func (bundle_entry_free);
  if (!collect_bundle (file, file, files))
    return NULL;
  g_ptr_array_sort (files, compare_bundle_entries);
  g_autoptr (GChecksum) checksum = g_checksum_new (G_CHECKSUM_SHA256);
  for (guint i = 0; i < files->len; ++i)
    {
      const BundleEntry *entry = g_ptr_array_index (files, i);
      g_checksum_update (checksum, (const guint8 *) entry->name, strlen (entry->name) + 1);
      g_checksum_update (checksum, (const guint8 *) (entry->directory ? "D" : "F"), 1);
      if (!entry->directory)
        {
          g_autoptr (GFile) child = g_file_resolve_relative_path (file, entry->name);
          g_autoptr (GChecksum) child_hash = hash_file (child);
          if (!child_hash)
            return NULL;
          guint8 bytes[32];
          gsize size = sizeof (bytes);
          g_checksum_get_digest (child_hash, bytes, &size);
          g_checksum_update (checksum, bytes, size);
        }
    }
  return g_strdup (g_checksum_get_string (checksum));
}

gboolean
mesh_instance_shortcuts_record (const gchar *instance_root, const gchar *shortcut, GError **error)
{
  g_autofree gchar *path = mesh_fs_absolute (shortcut);
  g_autofree gchar *digest = fingerprint (path);
  if (!digest)
    {
      g_set_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "Cannot fingerprint shortcut %s", path);
      return FALSE;
    }

  g_autofree gchar *registry = registry_path (instance_root);
  g_autoptr (JsonObject) object = read_registry (registry);
  json_object_set_string_member (object, path, digest);
  g_autoptr (JsonNode) node = json_node_init_object (json_node_alloc (), object);
  g_autoptr (GBytes) bytes = mesh_json_to_text (node, FALSE);
  return mesh_fs_write (registry, bytes, error);
}

static GPtrArray *
owned_paths (const gchar *registry)
{
  GPtrArray *paths = g_ptr_array_new_with_free_func (g_free);
  g_autoptr (JsonObject) entries = read_registry (registry);
  JsonObjectIter iterator;
  const gchar *path;
  JsonNode *value;
  json_object_iter_init (&iterator, entries);
  while (json_object_iter_next (&iterator, &path, &value))
    {
      const gchar *expected = mesh_json_require_string (value, path, NULL);
      if (expected && *expected && g_path_is_absolute (path))
        {
          g_autofree gchar *digest = fingerprint (path);
          if (g_strcmp0 (expected, digest) == 0)
            g_ptr_array_add (paths, g_strdup (path));
        }
    }
  return paths;
}

guint
mesh_instance_shortcuts_count (const gchar *instance_root)
{
  g_autofree gchar *registry = registry_path (instance_root);
  g_autoptr (GPtrArray) paths = owned_paths (registry);
  return paths->len;
}

void
mesh_instance_shortcuts_remove (const gchar *instance_root)
{
  g_autofree gchar *registry = registry_path (instance_root);
  g_autoptr (GPtrArray) paths = owned_paths (registry);
  for (guint i = 0; i < paths->len; ++i)
    {
      const gchar *path = g_ptr_array_index (paths, i);
      g_autoptr (GError) error = NULL;
      if (!mesh_fs_remove (path, &error))
        g_warning ("Could not remove shortcut %s: %s", path, error->message);
    }
  g_unlink (registry);
}
