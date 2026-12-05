#pragma once

#include "mesh-version-file.h"

G_BEGIN_DECLS

MeshVersionFile *mesh_mojang_version_read (JsonNode *document, GError **error);
JsonNode *mesh_mojang_version_write (MeshVersionFile *file);

G_END_DECLS
