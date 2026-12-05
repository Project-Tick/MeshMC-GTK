#pragma once

#include <gio/gio.h>

G_BEGIN_DECLS

typedef struct _MeshNetSink MeshNetSink;

MeshNetSink *mesh_net_sink_for_bytes (void);
gboolean mesh_net_sink_write (MeshNetSink *sink, GBytes *chunk, GCancellable *cancellable, GError **error);
gboolean mesh_net_sink_commit (MeshNetSink *sink, GCancellable *cancellable, GBytes **body, GError **error);
void mesh_net_sink_free (MeshNetSink *sink);

G_DEFINE_AUTOPTR_CLEANUP_FUNC (MeshNetSink, mesh_net_sink_free)

G_END_DECLS
