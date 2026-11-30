#pragma once
#include "modplatform/ContentProviderModel.h"

G_BEGIN_DECLS
MeshContentProject *mesh_modrinth_parse_project (JsonObject *object);
MeshDownloadItem *mesh_modrinth_parse_version (JsonObject *version, const MeshContentProjectInfo *project);
JsonObject *mesh_modrinth_primary_file (JsonObject *version);
gchar *mesh_modrinth_render_description (const gchar *markdown);
G_END_DECLS
