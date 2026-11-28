#pragma once

#include "VersionFile.h"

MeshVersionFile *mesh_onesix_version_read (JsonObject *object, gboolean require_order, GError **error);
JsonNode *mesh_onesix_version_write (MeshVersionFile *file);
