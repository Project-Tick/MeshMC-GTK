#pragma once

#include "mesh-json.h"
#include "mesh-net-action.h"

G_BEGIN_DECLS

typedef struct _SoupSession SoupSession;

/* The array has one entry per digest in request order. Each entry is an
 * owned file object or NULL if the digest was not found. */
GPtrArray *mesh_modrinth_hash_lookup_parse (GBytes *body, const gchar *const *hashes, GError **error);
void mesh_modrinth_hash_lookup_async (SoupSession *session, const gchar *const *hashes, GCancellable *cancellable, MeshNetProgress progress, gpointer progress_data, GAsyncReadyCallback callback, gpointer data);
GPtrArray *mesh_modrinth_hash_lookup_finish (SoupSession *session, GAsyncResult *result, GError **error);

G_END_DECLS
