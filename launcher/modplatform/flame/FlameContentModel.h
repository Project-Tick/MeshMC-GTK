#pragma once
#include "modplatform/ContentProviderModel.h"

G_BEGIN_DECLS
MeshContentProject *mesh_curseforge_parse_project (JsonObject *object);
MeshDownloadItem *mesh_curseforge_parse_version (JsonObject *file, const MeshContentProjectInfo *project);
const gchar *mesh_curseforge_sha1 (JsonObject *file);
G_END_DECLS
