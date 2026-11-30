#pragma once
#include "modplatform/ContentProviderModel.h"
#include "modplatform/ManagedPackVersions.h"
G_BEGIN_DECLS
MeshContentProject *mesh_flame_index_pack (JsonObject *object);
GPtrArray *mesh_flame_index_versions (GBytes *bytes, GError **error);
G_END_DECLS
