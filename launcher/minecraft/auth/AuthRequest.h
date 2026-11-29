#pragma once

#include <libsoup/soup.h>

G_BEGIN_DECLS

typedef struct
{
  guint status;
  GBytes *body;
} MeshAuthReply;

void mesh_auth_request_async (SoupSession *session, SoupMessage *message, GCancellable *cancellable, GAsyncReadyCallback callback, gpointer data);
MeshAuthReply *mesh_auth_request_finish (SoupSession *session, GAsyncResult *result, GError **error);
void mesh_auth_reply_free (MeshAuthReply *reply);

G_DEFINE_AUTOPTR_CLEANUP_FUNC (MeshAuthReply, mesh_auth_reply_free)

G_END_DECLS
