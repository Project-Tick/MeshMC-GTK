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

#pragma once

#include <string.h>

#include <glib.h>

G_BEGIN_DECLS

typedef struct _MeshPrefixTree
{
  GTree *children;
  gchar separator;
  gboolean contained;
} MeshPrefixTree;

static inline void mesh_prefix_tree_free (MeshPrefixTree *tree);

static inline gint
mesh_prefix_tree_compare (gconstpointer a, gconstpointer b, gpointer unused)
{
  (void) unused;
  return g_strcmp0 (a, b);
}

static inline void
mesh_prefix_tree_free_child (gpointer child)
{
  mesh_prefix_tree_free (child);
}

static inline MeshPrefixTree *
mesh_prefix_tree_new (gchar separator, gboolean contained)
{
  MeshPrefixTree *tree = g_new (MeshPrefixTree, 1);
  tree->children = g_tree_new_full (mesh_prefix_tree_compare, NULL, g_free, mesh_prefix_tree_free_child);
  tree->separator = separator;
  tree->contained = contained;
  return tree;
}

static inline void
mesh_prefix_tree_free (MeshPrefixTree *tree)
{
  g_tree_unref (tree->children);
  g_free (tree);
}

G_DEFINE_AUTOPTR_CLEANUP_FUNC (MeshPrefixTree, mesh_prefix_tree_free)

static inline void
mesh_prefix_tree_clear (MeshPrefixTree *tree)
{
  g_tree_destroy (tree->children);
  tree->children = g_tree_new_full (mesh_prefix_tree_compare, NULL, g_free, mesh_prefix_tree_free_child);
}

static inline MeshPrefixTree *
mesh_prefix_tree_insert (MeshPrefixTree *tree, const gchar *path)
{
  const gchar separator[] = { tree->separator, 0 };
  g_auto (GStrv) parts = *path ? g_strsplit (path, separator, -1) : g_new0 (gchar *, 2);
  if (!*path)
    parts[0] = g_strdup ("");
  for (gchar **part = parts; *part; ++part)
    {
      MeshPrefixTree *child = g_tree_lookup (tree->children, *part);
      if (!child)
        {
          child = mesh_prefix_tree_new (tree->separator, FALSE);
          g_tree_insert (tree->children, g_strdup (*part), child);
        }
      tree = child;
    }
  mesh_prefix_tree_clear (tree);
  tree->contained = TRUE;
  return tree;
}

static inline const MeshPrefixTree *
mesh_prefix_tree_find (const MeshPrefixTree *tree, const gchar *path)
{
  const gchar *rest = strchr (path, tree->separator);
  if (!rest)
    return g_tree_lookup (tree->children, path);
  g_autofree gchar *part = g_strndup (path, rest - path);
  const MeshPrefixTree *child = g_tree_lookup (tree->children, part);
  return child ? mesh_prefix_tree_find (child, rest + 1) : NULL;
}

static inline gchar *
mesh_prefix_tree_cover (const MeshPrefixTree *tree, const gchar *path)
{
  if (tree->contained)
    return g_strdup ("");

  const gchar *rest = strchr (path, tree->separator);
  g_autofree gchar *part = rest ? g_strndup (path, rest - path) : g_strdup (path);
  const MeshPrefixTree *child = g_tree_lookup (tree->children, part);
  if (!child)
    return NULL;
  g_autofree gchar *cover = mesh_prefix_tree_cover (child, rest ? rest + 1 : "");
  if (!cover)
    return NULL;
  if (!*cover)
    return g_steal_pointer (&part);
  const gchar separator[] = { tree->separator, 0 };
  return g_strconcat (part, separator, cover, NULL);
}

static inline gboolean
mesh_prefix_tree_covers (const MeshPrefixTree *tree, const gchar *path)
{
  g_autofree gchar *cover = mesh_prefix_tree_cover (tree, path);
  return cover != NULL;
}

static inline gboolean
mesh_prefix_tree_remove (MeshPrefixTree *tree, const gchar *path)
{
  if (!*path)
    {
      if (tree->contained)
        tree->contained = FALSE;
      else
        mesh_prefix_tree_clear (tree);
      return TRUE;
    }
  const gchar *rest = strchr (path, tree->separator);
  g_autofree gchar *part = rest ? g_strndup (path, rest - path) : g_strdup (path);
  MeshPrefixTree *child = g_tree_lookup (tree->children, part);
  if (!child || !mesh_prefix_tree_remove (child, rest ? rest + 1 : ""))
    return FALSE;
  if (!child->contained && !g_tree_nnodes (child->children))
    g_tree_remove (tree->children, part);
  return TRUE;
}

typedef struct
{
  GPtrArray *items;
  const gchar *prefix;
} MeshPrefixTreeList;

static inline gboolean
mesh_prefix_tree_collect (gpointer key, gpointer value, gpointer data)
{
  const MeshPrefixTreeList *list = data;
  const MeshPrefixTree *child = value;
  g_autofree gchar *path = g_strconcat (list->prefix, key, NULL);
  const gchar separator[] = { child->separator, 0 };
  g_autofree gchar *prefix = g_strconcat (path, separator, NULL);
  MeshPrefixTreeList nested = { list->items, prefix };
  g_tree_foreach (child->children, mesh_prefix_tree_collect, &nested);
  if (child->contained)
    g_ptr_array_add (list->items, g_steal_pointer (&path));
  return FALSE;
}

static inline GPtrArray *
mesh_prefix_tree_list (const MeshPrefixTree *tree)
{
  MeshPrefixTreeList list = { g_ptr_array_new_with_free_func (g_free), "" };
  g_tree_foreach (tree->children, mesh_prefix_tree_collect, &list);
  return list.items;
}

G_END_DECLS
