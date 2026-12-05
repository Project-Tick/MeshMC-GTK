#include "mesh-fs-tree-matcher.h"
#include "mesh-multi-matcher.h"
#include "mesh-regexp-matcher.h"

static void
regexp_modes (void)
{
  g_autoptr (GError) error = NULL;
  g_autoptr (MeshPathMatcher) basename = mesh_regexp_matcher_new ("^latest[.]log$", TRUE, &error);
  g_assert_no_error (error);
  g_assert_true (mesh_path_matcher_matches (basename, "instance/logs/latest.log"));
  g_assert_false (mesh_path_matcher_matches (basename, "instance/logs/Latest.log"));
  g_autoptr (MeshPathMatcher) relative = mesh_regexp_matcher_new ("^logs/latest[.]log$", FALSE, &error);
  g_assert_no_error (error);
  g_assert_true (mesh_path_matcher_matches (relative, "logs/Latest.LOG"));
  g_assert_false (mesh_path_matcher_matches (relative, "world/logs/latest.log"));
  g_autoptr (MeshPathMatcher) invalid = mesh_regexp_matcher_new ("(", TRUE, &error);
  g_assert_null (invalid);
  g_assert_error (error, G_REGEX_ERROR, G_REGEX_ERROR_UNMATCHED_PARENTHESIS);
}

static void
matching_tree_and_children (void)
{
  g_autoptr (MeshPrefixTree) tree = mesh_prefix_tree_new ('/', FALSE);
  mesh_prefix_tree_insert (tree, "config");
  g_autoptr (MeshPathMatcher) prefix = mesh_fs_tree_matcher_new (tree);
  g_autoptr (MeshPathMatcher) name = mesh_regexp_matcher_new ("^instance[.]cfg$", TRUE, NULL);
  MeshPathMatcher *children[] = { prefix, name };
  g_autoptr (MeshPathMatcher) group = mesh_multi_matcher_new (children, G_N_ELEMENTS (children));
  g_clear_pointer (&prefix, mesh_path_matcher_unref);
  g_clear_pointer (&name, mesh_path_matcher_unref);
  g_assert_true (mesh_path_matcher_filter ("config/options.txt", group));
  g_assert_false (mesh_path_matcher_matches (group, "configuration/options.txt"));
  g_assert_true (mesh_path_matcher_matches (group, "data/instance.cfg"));
  mesh_prefix_tree_remove (tree, "config");
  g_assert_false (mesh_path_matcher_matches (group, "config/options.txt"));
  mesh_prefix_tree_insert (tree, "world/saves");
  g_assert_true (mesh_path_matcher_matches (group, "world/saves/2026"));
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add_func ("/pathmatcher/regexp-modes", regexp_modes);
  g_test_add_func ("/pathmatcher/tree-and-composition", matching_tree_and_children);
  return g_test_run ();
}
