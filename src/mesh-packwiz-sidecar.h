#pragma once

#include "mesh-mod-metadata-index.h"

G_BEGIN_DECLS

gboolean mesh_packwiz_is_sidecar (const gchar *filename);
gchar *mesh_packwiz_slug (const gchar *filename);
gchar *mesh_packwiz_filename (const MeshModOrigin *origin, gboolean fallback);
GBytes *mesh_packwiz_serialize (const MeshModOrigin *origin);
MeshModOrigin *mesh_packwiz_parse (GBytes *bytes, const gchar *slug_hint, GError **error);

G_END_DECLS
