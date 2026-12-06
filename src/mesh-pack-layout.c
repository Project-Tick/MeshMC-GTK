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

#include "mesh-pack-layout.h"

#include "mesh-zip.h"

static gboolean
directory_matches (const gchar *root, gboolean shaders)
{
  g_autofree gchar *subdirectory = g_build_filename (root, shaders ? "shaders" : "data", NULL);
  if (!g_file_test (subdirectory, G_FILE_TEST_IS_DIR))
    return FALSE;
  if (shaders)
    return TRUE;
  g_autofree gchar *manifest = g_build_filename (root, "pack.mcmeta", NULL);
  return g_file_test (manifest, G_FILE_TEST_IS_REGULAR);
}

static gboolean
check_directories (const gchar *path, gboolean shaders)
{
  if (directory_matches (path, shaders))
    return TRUE;
  g_autoptr (GDir) dir = g_dir_open (path, 0, NULL);
  const gchar *name;
  while (dir && (name = g_dir_read_name (dir)))
    {
      g_autofree gchar *child = g_build_filename (path, name, NULL);
      if (g_file_test (child, G_FILE_TEST_IS_DIR) && directory_matches (child, shaders))
        return TRUE;
    }
  return FALSE;
}

static const gchar *
normalized_name (gchar *path)
{
  for (gchar *p = path; *p; ++p)
    if (*p == '\\')
      *p = '/';
  while (*path == '/' || g_str_has_prefix (path, "./"))
    path += *path == '/' ? 1 : 2;
  return path;
}

gboolean
mesh_pack_layout_is_shader (const gchar *path)
{
  if (g_file_test (path, G_FILE_TEST_IS_DIR))
    return check_directories (path, TRUE);
  g_autoptr (GPtrArray) entries = mesh_zip_list_entries (path, NULL);
  for (guint i = 0; entries && i < entries->len; ++i)
    {
      g_autofree gchar *lower = g_ascii_strdown (normalized_name (entries->pdata[i]), -1);
      if (g_str_has_prefix (lower, "shaders/") || strstr (lower, "/shaders/"))
        return TRUE;
    }
  return FALSE;
}

gboolean
mesh_pack_layout_is_datapack (const gchar *path)
{
  if (g_file_test (path, G_FILE_TEST_IS_DIR))
    return check_directories (path, FALSE);
  g_autoptr (GPtrArray) entries = mesh_zip_list_entries (path, NULL);
  g_autoptr (GHashTable) data = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, NULL);
  g_autoptr (GPtrArray) manifests = g_ptr_array_new ();
  for (guint i = 0; entries && i < entries->len; ++i)
    {
      const gchar *name = normalized_name (entries->pdata[i]);
      const gchar *first = strchr (name, '/');
      const gchar *root_file = first ? first + 1 : name;
      if (g_str_equal (root_file, "pack.mcmeta"))
        g_ptr_array_add (manifests, (gpointer) name);
      if (!g_ascii_strncasecmp (name, "data/", 5) && name[5])
        g_hash_table_add (data, g_strdup (""));
      if (first && !g_ascii_strncasecmp (first + 1, "data/", 5) && first[6])
        g_hash_table_add (data, g_ascii_strdown (name, first - name));
    }
  for (guint i = 0; i < manifests->len; ++i)
    {
      const gchar *name = manifests->pdata[i];
      const gchar *first = strchr (name, '/');
      g_autofree gchar *root = g_ascii_strdown (name, first ? first - name : 0);
      if (g_hash_table_contains (data, root))
        return TRUE;
    }
  return FALSE;
}
