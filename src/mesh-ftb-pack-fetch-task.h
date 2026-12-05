#pragma once
#include "mesh-pack-helpers.h"
G_BEGIN_DECLS
GPtrArray *mesh_ftb_catalogue_parse (GBytes *bytes, MeshFtbPackType type, const gchar *code, GError **error);
void mesh_ftb_catalogue_fetch_async (MeshFtbPackType type, const gchar *code, GCancellable *cancel, GAsyncReadyCallback callback, gpointer data);
GPtrArray *mesh_ftb_catalogue_fetch_finish (GAsyncResult *result, GError **error);
G_END_DECLS
