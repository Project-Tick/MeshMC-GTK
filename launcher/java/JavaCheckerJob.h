#pragma once

#include "java/JavaChecker.h"

typedef void (*MeshJavaProbeProgress)(guint finished, guint total, gpointer data);

/* Returns results in input order, including invalid probes. A cancelled job returns G_IO_ERROR_CANCELLED. */
void mesh_java_probe_async(const gchar *const *paths, const MeshJavaCheckOptions *defaults,
                           GCancellable *cancellable, MeshJavaProbeProgress progress, gpointer progress_data,
                           GAsyncReadyCallback callback, gpointer data);
GPtrArray *mesh_java_probe_finish(GAsyncResult *result, GError **error);
