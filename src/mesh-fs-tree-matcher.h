#pragma once

#include "mesh-i-path-matcher.h"
#include "mesh-separator-prefix-tree.h"

G_BEGIN_DECLS

/* The tree remains owned by the caller and must outlive the matcher. */
MeshPathMatcher *mesh_fs_tree_matcher_new (const MeshPrefixTree *tree);

G_END_DECLS
