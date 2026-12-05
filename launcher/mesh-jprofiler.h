#pragma once

#include "mesh-base-profiler.h"

G_BEGIN_DECLS

void mesh_jprofiler_register_settings (MeshSettings *settings);
gboolean mesh_jprofiler_check (const gchar *path, GError **error);
MeshProfiler *mesh_jprofiler_new (MeshSettings *settings);

G_END_DECLS
