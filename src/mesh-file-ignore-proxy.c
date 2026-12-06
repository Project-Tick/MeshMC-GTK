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

#include "mesh-file-ignore-proxy.h"
#include "mesh-file-system.h"
#include "mesh-fs-tree-matcher.h"
#include "mesh-strings.h"

struct _MeshFileIgnore
{
  GObject parent;
  GFile *root;
  MeshPrefixTree *blocked;
  MeshPrefixTree *ignored;
  MeshPathMatcher *blocked_paths;
  MeshPathMatcher *ignored_paths;
  gchar **names;
  gchar **suffixes;
};

struct _MeshExportFile
{
  GObject parent;
  gchar *relative;
  GFileInfo *info;
};

G_DEFINE_TYPE (MeshFileIgnore, mesh_file_ignore, G_TYPE_OBJECT)
G_DEFINE_TYPE (MeshExportFile, mesh_export_file, G_TYPE_OBJECT)

static guint changed_signal;

static void
filter_finalize (GObject *object)
{
  MeshFileIgnore *filter = MESH_FILE_IGNORE (object);
  g_clear_object (&filter->root);
  mesh_path_matcher_unref (filter->blocked_paths);
  mesh_path_matcher_unref (filter->ignored_paths);
  mesh_prefix_tree_free (filter->blocked);
  mesh_prefix_tree_free (filter->ignored);
  g_strfreev (filter->names);
  g_strfreev (filter->suffixes);
  G_OBJECT_CLASS (mesh_file_ignore_parent_class)->finalize (object);
}

static void
mesh_file_ignore_class_init (MeshFileIgnoreClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = filter_finalize;
  changed_signal = g_signal_new ("changed", G_TYPE_FROM_CLASS (klass), G_SIGNAL_RUN_LAST,
                                 0, NULL, NULL, NULL, G_TYPE_NONE, 1, G_TYPE_STRING);
}

static void
mesh_file_ignore_init (MeshFileIgnore *filter)
{
  filter->blocked = mesh_prefix_tree_new ('/', FALSE);
  filter->ignored = mesh_prefix_tree_new ('/', FALSE);
  filter->blocked_paths = mesh_fs_tree_matcher_new (filter->blocked);
  filter->ignored_paths = mesh_fs_tree_matcher_new (filter->ignored);
}

static void
file_finalize (GObject *object)
{
  MeshExportFile *file = MESH_EXPORT_FILE (object);
  g_free (file->relative);
  g_clear_object (&file->info);
  G_OBJECT_CLASS (mesh_export_file_parent_class)->finalize (object);
}

static void
mesh_export_file_class_init (MeshExportFileClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = file_finalize;
}

static void
mesh_export_file_init (MeshExportFile *file)
{
  (void) file;
}

MeshFileIgnore *
mesh_file_ignore_new (const gchar *root)
{
  MeshFileIgnore *filter = g_object_new (MESH_TYPE_FILE_IGNORE, NULL);
  filter->root = g_file_new_for_path (root);
  return filter;
}

static void
replace_paths (MeshPrefixTree *tree, const gchar *const *paths)
{
  mesh_prefix_tree_clear (tree);
  for (; paths && *paths; ++paths)
    if (**paths)
      mesh_prefix_tree_insert (tree, *paths);
}

void
mesh_file_ignore_set_ignored (MeshFileIgnore *filter, const gchar *const *names, const gchar *const *suffixes, const gchar *const *paths)
{
  g_strfreev (filter->names);
  g_strfreev (filter->suffixes);
  filter->names = g_strdupv ((gchar **) names);
  filter->suffixes = g_strdupv ((gchar **) suffixes);
  replace_paths (filter->ignored, paths);
  g_signal_emit (filter, changed_signal, 0, NULL);
}

void
mesh_file_ignore_set_blocked (MeshFileIgnore *filter, const gchar *const *paths)
{
  replace_paths (filter->blocked, paths);
  g_signal_emit (filter, changed_signal, 0, NULL);
}

GPtrArray *
mesh_file_ignore_get_blocked (MeshFileIgnore *filter)
{
  return mesh_prefix_tree_list (filter->blocked);
}

static gboolean
ignored (MeshFileIgnore *filter, const gchar *relative)
{
  const gchar *slash = strrchr (relative, '/');
  const gchar *name = slash ? slash + 1 : relative;
  if (filter->names && g_strv_contains ((const gchar *const *) filter->names, name))
    return TRUE;
  for (gchar **suffix = filter->suffixes; suffix && *suffix; ++suffix)
    if (g_str_has_suffix (name, *suffix))
      return TRUE;
  return mesh_path_matcher_matches (filter->ignored_paths, relative);
}

gboolean
mesh_file_ignore_path (const gchar *relative, gpointer data)
{
  MeshFileIgnore *filter = MESH_FILE_IGNORE (data);
  return ignored (filter, relative) || mesh_path_matcher_matches (filter->blocked_paths, relative);
}

MeshExportState
mesh_file_ignore_state (MeshFileIgnore *filter, const gchar *relative)
{
  if (mesh_path_matcher_matches (filter->blocked_paths, relative))
    return MESH_EXPORT_EXCLUDED;
  return mesh_prefix_tree_find (filter->blocked, relative) ? MESH_EXPORT_PARTIAL : MESH_EXPORT_INCLUDED;
}

static gboolean
enumerate_siblings (MeshFileIgnore *filter, GFile *directory, GFile *included, GPtrArray *siblings, GError **error)
{
  g_autoptr (GFileEnumerator) listing = g_file_enumerate_children (
      directory, G_FILE_ATTRIBUTE_STANDARD_NAME, G_FILE_QUERY_INFO_NOFOLLOW_SYMLINKS, NULL, error);
  if (!listing)
    return FALSE;
  for (;;)
    {
      GFile *file;
      if (!g_file_enumerator_iterate (listing, NULL, &file, NULL, error))
        return FALSE;
      if (!file)
        return TRUE;
      if (g_file_equal (file, included))
        continue;
      if (g_file_has_prefix (included, file))
        {
          if (!enumerate_siblings (filter, file, included, siblings, error))
            return FALSE;
        }
      else
        g_ptr_array_add (siblings, g_file_get_relative_path (filter->root, file));
    }
}

gboolean
mesh_file_ignore_set_state (MeshFileIgnore *filter, const gchar *relative, MeshExportState state, GError **error)
{
  g_autoptr (GFile) path = g_file_resolve_relative_path (filter->root, relative);
  g_autofree gchar *canonical = g_file_get_relative_path (filter->root, path);
  if (!canonical || !*canonical || state < MESH_EXPORT_EXCLUDED || state > MESH_EXPORT_INCLUDED)
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT, "Invalid export selection");
      return FALSE;
    }
  if (state == MESH_EXPORT_EXCLUDED)
    mesh_prefix_tree_insert (filter->blocked, canonical);
  else
    {
      g_autofree gchar *cover = mesh_prefix_tree_cover (filter->blocked, canonical);
      if (cover && !g_str_equal (cover, canonical))
        {
          g_autoptr (GFile) ancestor = g_file_resolve_relative_path (filter->root, cover);
          g_autoptr (GPtrArray) siblings = g_ptr_array_new_with_free_func (g_free);
          if (!enumerate_siblings (filter, ancestor, path, siblings, error))
            return FALSE;
          mesh_prefix_tree_remove (filter->blocked, cover);
          for (guint i = 0; i < siblings->len; ++i)
            mesh_prefix_tree_insert (filter->blocked, siblings->pdata[i]);
        }
      else
        {
          mesh_prefix_tree_remove (filter->blocked, canonical);
          /* Checking a partial row includes the whole subtree. */
          if (mesh_prefix_tree_find (filter->blocked, canonical))
            mesh_prefix_tree_remove (filter->blocked, canonical);
        }
    }
  g_signal_emit (filter, changed_signal, 0, canonical);
  return TRUE;
}

gboolean
mesh_file_ignore_should_expand (MeshFileIgnore *filter, const gchar *relative)
{
  const MeshPrefixTree *node = mesh_prefix_tree_find (filter->blocked, relative);
  return node && g_tree_nnodes (node->children) > 0;
}

gboolean
mesh_file_ignore_load (MeshFileIgnore *filter, const gchar *path, GError **error)
{
  g_autofree gchar *text = NULL;
  g_autoptr (GError) failure = NULL;
  if (!g_file_get_contents (path, &text, NULL, &failure))
    {
      if (g_error_matches (failure, G_FILE_ERROR, G_FILE_ERROR_NOENT))
        return TRUE;
      g_propagate_error (error, g_steal_pointer (&failure));
      return FALSE;
    }
  g_auto (GStrv) lines = g_strsplit (text, "\n", -1);
  mesh_file_ignore_set_blocked (filter, (const gchar *const *) lines);
  return TRUE;
}

gboolean
mesh_file_ignore_save (MeshFileIgnore *filter, const gchar *path, GError **error)
{
  g_autoptr (GPtrArray) paths = mesh_file_ignore_get_blocked (filter);
  g_ptr_array_add (paths, NULL);
  g_autofree gchar *text = g_strjoinv ("\n", (gchar **) paths->pdata);
  g_autoptr (GBytes) bytes = g_bytes_new_static (text, strlen (text));
  return mesh_fs_write (path, bytes, error);
}

const gchar *
mesh_export_file_path (MeshExportFile *file)
{
  return file->relative;
}

GFileInfo *
mesh_export_file_info (MeshExportFile *file)
{
  return file->info;
}

typedef struct
{
  MeshFileIgnore *filter;
  gboolean sort_by_size;
  gboolean ascending;
} TreeModel;

static void
tree_free (gpointer data)
{
  TreeModel *tree = data;
  g_object_unref (tree->filter);
  g_free (tree);
}

static gint
compare_files (gconstpointer a, gconstpointer b, gpointer data)
{
  const TreeModel *tree = data;
  MeshExportFile *left = *(MeshExportFile *const *) a;
  MeshExportFile *right = *(MeshExportFile *const *) b;
  const gboolean left_dir = g_file_info_get_file_type (left->info) == G_FILE_TYPE_DIRECTORY;
  const gboolean right_dir = g_file_info_get_file_type (right->info) == G_FILE_TYPE_DIRECTORY;
  if (left_dir != right_dir)
    return left_dir ? -1 : 1;
  if (tree->sort_by_size && !left_dir)
    {
      const goffset first = g_file_info_get_size (left->info);
      const goffset second = g_file_info_get_size (right->info);
      if (first != second)
        return (first < second) == tree->ascending ? -1 : 1;
    }
  const gchar *first = g_file_info_get_display_name (left->info);
  const gchar *second = g_file_info_get_display_name (right->info);
  return tree->ascending ? mesh_strings_natural_compare (first, second, FALSE) : mesh_strings_natural_compare (second, first, FALSE);
}

static GListStore *
list_folder (TreeModel *tree, GFile *folder)
{
  GListStore *children = g_list_store_new (MESH_TYPE_EXPORT_FILE);
  const gchar *attrs = "standard::name,standard::display-name,standard::size,standard::type,standard::is-symlink";
  g_autoptr (GFileEnumerator) listing = g_file_enumerate_children (folder, attrs, G_FILE_QUERY_INFO_NONE, NULL, NULL);
  if (!listing)
    return children;

  g_autoptr (GPtrArray) rows = g_ptr_array_new_with_free_func (g_object_unref);
  for (;;)
    {
      GFile *path;
      GFileInfo *info;
      if (!g_file_enumerator_iterate (listing, &info, &path, NULL, NULL) || !path)
        break;
      g_autofree gchar *relative = g_file_get_relative_path (tree->filter->root, path);
      if (ignored (tree->filter, relative))
        continue;
      MeshExportFile *file = g_object_new (MESH_TYPE_EXPORT_FILE, NULL);
      file->relative = g_steal_pointer (&relative);
      file->info = g_object_ref (info);
      g_ptr_array_add (rows, file);
    }
  g_ptr_array_sort_with_data (rows, compare_files, tree);
  g_list_store_splice (children, 0, 0, rows->pdata, rows->len);
  return children;
}

static GListModel *
list_children (gpointer item, gpointer data)
{
  MeshExportFile *file = item;
  TreeModel *tree = data;
  if (g_file_info_get_file_type (file->info) != G_FILE_TYPE_DIRECTORY || g_file_info_get_is_symlink (file->info))
    return NULL;
  g_autoptr (GFile) folder = g_file_resolve_relative_path (tree->filter->root, file->relative);
  return G_LIST_MODEL (list_folder (tree, folder));
}

GtkTreeListModel *
mesh_file_ignore_tree_model_at (MeshFileIgnore *filter, const gchar *relative, gboolean sort_by_size, gboolean ascending)
{
  g_autoptr (GFile) folder = relative && *relative ? g_file_resolve_relative_path (filter->root, relative) : g_object_ref (filter->root);
  TreeModel *tree = g_new (TreeModel, 1);
  *tree = (TreeModel){ g_object_ref (filter), sort_by_size, ascending };
  return gtk_tree_list_model_new (G_LIST_MODEL (list_folder (tree, folder)), FALSE, FALSE,
                                  list_children, tree, tree_free);
}

GtkTreeListModel *
mesh_file_ignore_tree_model (MeshFileIgnore *filter, gboolean sort_by_size, gboolean ascending)
{
  return mesh_file_ignore_tree_model_at (filter, NULL, sort_by_size, ascending);
}
