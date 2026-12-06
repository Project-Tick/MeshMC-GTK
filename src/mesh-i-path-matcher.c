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

#include "mesh-fs-tree-matcher.h"
#include "mesh-multi-matcher.h"
#include "mesh-regexp-matcher.h"

struct _MeshPathMatcher
{
  gatomicrefcount refs;
  MeshPathFilter matches;
  gpointer data;
  GDestroyNotify destroy;
};

static MeshPathMatcher *
matcher_new (MeshPathFilter matches, gpointer data, GDestroyNotify destroy)
{
  MeshPathMatcher *matcher = g_new0 (MeshPathMatcher, 1);
  g_atomic_ref_count_init (&matcher->refs);
  matcher->matches = matches;
  matcher->data = data;
  matcher->destroy = destroy;
  return matcher;
}

MeshPathMatcher *
mesh_path_matcher_ref (MeshPathMatcher *matcher)
{
  g_atomic_ref_count_inc (&matcher->refs);
  return matcher;
}

void
mesh_path_matcher_unref (MeshPathMatcher *matcher)
{
  if (g_atomic_ref_count_dec (&matcher->refs))
    {
      if (matcher->destroy)
        matcher->destroy (matcher->data);
      g_free (matcher);
    }
}

gboolean
mesh_path_matcher_matches (const MeshPathMatcher *matcher, const gchar *path)
{
  return matcher && path && matcher->matches (path, matcher->data);
}

gboolean
mesh_path_matcher_filter (const gchar *path, gpointer matcher)
{
  return mesh_path_matcher_matches (matcher, path);
}

static gboolean
match_regexp (const gchar *path, gpointer data)
{
  return g_regex_match (data, path, 0, NULL);
}

static gboolean
match_basename (const gchar *path, gpointer data)
{
  const gchar *slash = strrchr (path, '/');
#ifdef G_OS_WIN32
  const gchar *backslash = strrchr (path, '\\');
  if (backslash && (!slash || backslash > slash))
    slash = backslash;
#endif
  return match_regexp (slash ? slash + 1 : path, data);
}

MeshPathMatcher *
mesh_regexp_matcher_new (const gchar *pattern, gboolean case_sensitive, GError **error)
{
  GRegex *regexp = g_regex_new (pattern, G_REGEX_OPTIMIZE | (case_sensitive ? 0 : G_REGEX_CASELESS), 0, error);
  if (!regexp)
    return NULL;
  return matcher_new (strchr (pattern, '/') ? match_regexp : match_basename, regexp, (GDestroyNotify) g_regex_unref);
}

static gboolean
match_children (const gchar *path, gpointer data)
{
  GPtrArray *children = data;
  for (guint i = 0; i < children->len; ++i)
    if (mesh_path_matcher_matches (children->pdata[i], path))
      return TRUE;
  return FALSE;
}

MeshPathMatcher *
mesh_multi_matcher_new (MeshPathMatcher *const *children, guint count)
{
  GPtrArray *retained = g_ptr_array_new_full (count, (GDestroyNotify) mesh_path_matcher_unref);
  for (guint i = 0; i < count; ++i)
    if (children[i])
      g_ptr_array_add (retained, mesh_path_matcher_ref (children[i]));
  return matcher_new (match_children, retained, (GDestroyNotify) g_ptr_array_unref);
}

static gboolean
match_tree (const gchar *path, gpointer data)
{
  return mesh_prefix_tree_covers (data, path);
}

MeshPathMatcher *
mesh_fs_tree_matcher_new (const MeshPrefixTree *tree)
{
  g_return_val_if_fail (tree != NULL, NULL);
  return matcher_new (match_tree, (gpointer) tree, NULL);
}
