#pragma once

#include "mesh-sink.h"

G_BEGIN_DECLS

MeshNetSink *mesh_net_sink_for_file (const gchar *path, GError **error);
gboolean mesh_net_file_has_data (const gchar *path);

G_END_DECLS
