#pragma once
#include "PackManifest.h"
G_BEGIN_DECLS
MeshDownloadItem *mesh_flame_resolve_file (const MeshFlameManifestFile *file, gchar **folder, GCancellable *cancel, GError **error);
G_END_DECLS
