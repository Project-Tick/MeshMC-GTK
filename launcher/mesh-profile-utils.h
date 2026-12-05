#pragma once

#include "mesh-version-file.h"

G_BEGIN_DECLS

GStrv mesh_profile_read_order (const gchar *path, GError **error);
gboolean mesh_profile_write_order (const gchar *path, const gchar *const *order, GError **error);

/* With text_only disabled this also reads legacy binary JSON patches. */
MeshVersionFile *mesh_profile_read_patch (const gchar *path, gboolean text_only, gboolean require_order, GError **error);
gboolean mesh_profile_write_patch (const gchar *path, MeshVersionFile *patch, GError **error);

/* Returns an owned patch. */
MeshVersionFile *mesh_profile_without_lwjgl (MeshVersionFile *patch, GError **error);

G_END_DECLS
