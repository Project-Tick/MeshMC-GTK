#pragma once

#include "mesh-i-path-matcher.h"

G_BEGIN_DECLS

/* Matches if any child matches. The returned matcher retains its children. */
MeshPathMatcher *mesh_multi_matcher_new (MeshPathMatcher *const *children, guint count);

G_END_DECLS
