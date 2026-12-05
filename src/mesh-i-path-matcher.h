#pragma once

#include "mesh-file-system.h"

G_BEGIN_DECLS

typedef struct _MeshPathMatcher MeshPathMatcher;

MeshPathMatcher *mesh_path_matcher_ref (MeshPathMatcher *matcher);
void mesh_path_matcher_unref (MeshPathMatcher *matcher);
gboolean mesh_path_matcher_matches (const MeshPathMatcher *matcher, const gchar *path);

/* MeshPathFilter adapter for file copying, archive traversal and directory watchers. */
gboolean mesh_path_matcher_filter (const gchar *path, gpointer matcher);

G_DEFINE_AUTOPTR_CLEANUP_FUNC (MeshPathMatcher, mesh_path_matcher_unref)

G_END_DECLS
