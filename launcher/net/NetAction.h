#pragma once

#include <gio/gio.h>

G_BEGIN_DECLS

typedef struct
{
    GBytes *body;
    gchar *uri;
    guint http_status;
    gboolean used_local_file;
} MeshNetResponse;

typedef void (*MeshNetProgress)(guint64 received, gint64 total, gpointer data);

#define MESH_TYPE_NET_ACTION (mesh_net_action_get_type())
G_DECLARE_DERIVABLE_TYPE(MeshNetAction, mesh_net_action, MESH, NET_ACTION, GObject)

struct _MeshNetActionClass
{
    GObjectClass parent_class;
    const gchar *(*name)(MeshNetAction *action);
    void (*run_async)(MeshNetAction *action, GCancellable *cancellable, MeshNetProgress progress, gpointer progress_data,
                       GAsyncReadyCallback callback, gpointer data);
    MeshNetResponse *(*run_finish)(MeshNetAction *action, GAsyncResult *result, GError **error);
};

const gchar *mesh_net_action_name(MeshNetAction *action);
void mesh_net_action_run_async(MeshNetAction *action, GCancellable *cancellable, MeshNetProgress progress,
                                gpointer progress_data, GAsyncReadyCallback callback, gpointer data);
MeshNetResponse *mesh_net_action_run_finish(MeshNetAction *action, GAsyncResult *result, GError **error);
void mesh_net_response_free(MeshNetResponse *response);

G_DEFINE_AUTOPTR_CLEANUP_FUNC(MeshNetResponse, mesh_net_response_free)

G_END_DECLS
