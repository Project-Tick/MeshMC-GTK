#pragma once

#include "launch/LaunchTask.h"
#include "settings/SettingsObject.h"

G_BEGIN_DECLS

#define MESH_TYPE_PROFILER (mesh_profiler_get_type ())
G_DECLARE_FINAL_TYPE (MeshProfiler, mesh_profiler, MESH, PROFILER, GObject)

typedef GStrv (*MeshProfilerPrepare) (MeshSettings *settings, gint64 pid, gchar **ready_message, GError **error);

MeshProfiler *mesh_profiler_new (MeshSettings *settings, MeshProfilerPrepare prepare);
/* Signals: ready-to-launch (message), abort-launch (message). Attach before starting
 * a launch that pauses with a running JVM. A ready-to-launch handler can ask for
 * confirmation before calling mesh_launch_task_proceed(). Without that handler
 * the launch resumes automatically. */
gboolean mesh_profiler_attach (MeshProfiler *profiler, MeshLaunchTask *launch, GError **error);
void mesh_profiler_abort (MeshProfiler *profiler);

G_END_DECLS
