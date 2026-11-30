#pragma once

#include "modplatform/PackContents.h"

G_BEGIN_DECLS

/* Archive may be a filesystem path or HTTPS URL. Unknown download hosts
 * require the caller's explicit approval. */
MeshInstanceTask *mesh_modrinth_pack_install_new (const gchar *archive, const gchar *project_id, const gchar *version_id, gboolean allow_external, gboolean allow_shipped);

G_END_DECLS
