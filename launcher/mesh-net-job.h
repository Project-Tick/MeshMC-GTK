#pragma once

#include "mesh-net-action.h"
#include "mesh-task.h"

G_BEGIN_DECLS

typedef enum
{
  MESH_NET_PART_WAITING,
  MESH_NET_PART_RUNNING,
  MESH_NET_PART_SUCCEEDED,
  MESH_NET_PART_FAILED
} MeshNetPartState;

typedef void (*MeshNetJobProgress) (guint index, MeshNetPartState state, guint attempt, guint64 received, gint64 total, gpointer data);
gchar *mesh_net_transfer_details (guint64 received, gint64 total);
gchar *mesh_net_file_count_details (guint completed, guint total);

/* Run at most six parts at once and retry each failed part up to three times. */
void mesh_net_job_run_async (const gchar *name, GPtrArray *actions, GCancellable *cancellable, MeshNetJobProgress progress, gpointer progress_data, GAsyncReadyCallback callback, gpointer data);
void mesh_net_job_run_with_steps_async (MeshTask *owner, const gchar *name, GPtrArray *actions, GCancellable *cancellable,
                                       MeshNetJobProgress progress, gpointer progress_data, GAsyncReadyCallback callback, gpointer data);
GPtrArray *mesh_net_job_run_finish (GAsyncResult *result, GStrv *failed, GError **error);

G_END_DECLS
