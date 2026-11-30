#pragma once

#include "modplatform/ContentProviderModel.h"
#include "tasks/Task.h"

G_BEGIN_DECLS

#define MESH_TYPE_MOD_UPDATE_CHECK (mesh_mod_update_check_get_type ())
G_DECLARE_FINAL_TYPE (MeshModUpdateCheck, mesh_mod_update_check, MESH, MOD_UPDATE_CHECK, MeshTask)

MeshModUpdateCheck *mesh_mod_update_check_new (SoupSession *session, MeshModMetadataIndex *index, MeshContentType type, const gchar *game_version, const gchar *loader);
/* Borrowed download plan. Completed checks remain available after cancellation. */
const GPtrArray *mesh_mod_update_check_results (MeshModUpdateCheck *check);

G_END_DECLS
