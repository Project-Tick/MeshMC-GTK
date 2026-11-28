#pragma once

#include <glib.h>

G_BEGIN_DECLS

typedef struct _MeshFilter MeshFilter;

MeshFilter *mesh_filter_new_contains (const gchar *needle);
MeshFilter *mesh_filter_new_exact (const gchar *pattern);
MeshFilter *mesh_filter_new_regex (const gchar *pattern, gboolean invert, GError **error);
gboolean mesh_filter_accepts (const MeshFilter *filter, const gchar *value);
void mesh_filter_free (MeshFilter *filter);

G_DEFINE_AUTOPTR_CLEANUP_FUNC (MeshFilter, mesh_filter_free)

G_END_DECLS
