#pragma once

#include <libsoup/soup.h>
#include "net/NetAction.h"

G_BEGIN_DECLS

typedef struct
{
    const gchar *uri;
    const gchar *user_agent;
    const gchar *curseforge_key;
    const gchar *paste_token;
} MeshJsonPostOptions;

void mesh_http_post_async(SoupSession *session, const MeshJsonPostOptions *options,
                           const gchar *content_type, const gchar *authorization, GBytes *body,
                           GCancellable *cancellable, MeshNetProgress progress, gpointer progress_data,
                           GAsyncReadyCallback callback, gpointer data);
GBytes *mesh_http_post_finish(SoupSession *session, GAsyncResult *result, guint *status, GError **error);

void mesh_json_post_async(SoupSession *session, const MeshJsonPostOptions *options, GBytes *body,
                           GCancellable *cancellable, MeshNetProgress progress, gpointer progress_data,
                           GAsyncReadyCallback callback, gpointer data);
GBytes *mesh_json_post_finish(SoupSession *session, GAsyncResult *result, GError **error);

G_END_DECLS
