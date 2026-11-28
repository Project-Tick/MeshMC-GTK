#pragma once

#include "net/JsonPost.h"

G_BEGIN_DECLS

typedef struct
{
    gchar *id;
    gchar *link;
} MeshPasteResult;

gsize mesh_paste_upload_limit(const gchar *token);
void mesh_paste_upload_async(SoupSession *session, const gchar *text, const gchar *token, const gchar *user_agent,
                              GCancellable *cancellable, MeshNetProgress progress, gpointer progress_data,
                              GAsyncReadyCallback callback, gpointer data);
MeshPasteResult *mesh_paste_upload_finish(SoupSession *session, GAsyncResult *result, GError **error);
void mesh_paste_result_free(MeshPasteResult *result);

G_DEFINE_AUTOPTR_CLEANUP_FUNC(MeshPasteResult, mesh_paste_result_free)

G_END_DECLS
