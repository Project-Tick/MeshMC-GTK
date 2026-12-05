#pragma once

#include "mesh-mod.h"

G_BEGIN_DECLS

MeshModDetails *mesh_mod_parse_local (const gchar *path, MeshModKind kind);
void mesh_mod_parse_local_async (MeshMod *mod, GCancellable *cancellable, GAsyncReadyCallback callback, gpointer data);
MeshModDetails *mesh_mod_parse_local_finish (MeshMod *mod, GAsyncResult *result, GError **error);

G_END_DECLS
