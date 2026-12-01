#pragma once

#include "PackProfile.h"

gboolean mesh_pack_profile_check_loaders (GPtrArray *components, GError **error);

G_BEGIN_DECLS

gboolean mesh_pack_profile_attach_local_patch (MeshPackProfile *profile, MeshComponent *component, GError **error);
MeshMetaIndex *mesh_pack_profile_metadata (MeshPackProfile *profile);
GPtrArray *mesh_pack_profile_snapshot (MeshPackProfile *profile, guint64 *revision);
gboolean mesh_pack_profile_commit (MeshPackProfile *profile, GPtrArray *components, guint64 revision, gboolean persist, GError **error);

G_END_DECLS
