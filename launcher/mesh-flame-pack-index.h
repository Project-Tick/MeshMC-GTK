#pragma once
#include "mesh-content-provider-model.h"
#include "mesh-managed-pack-versions.h"
G_BEGIN_DECLS
MeshContentProject *mesh_flame_index_pack (JsonObject *object);
GPtrArray *mesh_flame_index_versions (GBytes *bytes, GError **error);
G_END_DECLS
