#pragma once

#include "mesh-base-profiler.h"

G_BEGIN_DECLS

void mesh_jvisualvm_register_settings (MeshSettings *settings);
gboolean mesh_jvisualvm_check (const gchar *path, GError **error);
MeshProfiler *mesh_jvisualvm_new (MeshSettings *settings);

G_END_DECLS
