#pragma once

#include "mesh-i-path-matcher.h"

G_BEGIN_DECLS

/* Patterns containing a slash see the full path. Other patterns see its basename. */
MeshPathMatcher *mesh_regexp_matcher_new (const gchar *pattern, gboolean case_sensitive, GError **error);

G_END_DECLS
