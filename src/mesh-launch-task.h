#pragma once

#include "mesh-base-instance.h"
#include "mesh-launch-step.h"
#include "mesh-log-model.h"

#define MESH_TYPE_LAUNCH_TASK (mesh_launch_task_get_type ())
G_DECLARE_FINAL_TYPE (MeshLaunchTask, mesh_launch_task, MESH, LAUNCH_TASK, MeshTask)

/* Signals: ready-for-launch (), request-progress (MeshTask), request-logging (). */
MeshLaunchTask *mesh_launch_task_new (MeshInstance *instance);
gboolean mesh_launch_task_append (MeshLaunchTask *task, MeshLaunchStep *step);
gboolean mesh_launch_task_prepend (MeshLaunchTask *task, MeshLaunchStep *step);
MeshInstance *mesh_launch_task_instance (MeshLaunchTask *task);
const gchar *mesh_launch_task_create_native_directory (MeshLaunchTask *task, const gchar *path, GError **error);
const gchar *mesh_launch_task_native_directory (MeshLaunchTask *task);
MeshLogModel *mesh_launch_task_log_model (MeshLaunchTask *task);
void mesh_launch_task_log (MeshLaunchTask *task, MeshLogLevel level, const gchar *text);
void mesh_launch_task_request_logging (MeshLaunchTask *task);
void mesh_launch_task_set_censor (MeshLaunchTask *task, GHashTable *filter);
gchar *mesh_launch_task_censor (MeshLaunchTask *task, const gchar *text);
gchar *mesh_launch_task_substitute (MeshLaunchTask *task, const gchar *command);
void mesh_launch_task_set_pid (MeshLaunchTask *task, gint64 pid);
gint64 mesh_launch_task_pid (MeshLaunchTask *task);
gboolean mesh_launch_task_waiting (MeshLaunchTask *task);
void mesh_launch_task_proceed (MeshLaunchTask *task);
void mesh_launch_task_wait (MeshLaunchTask *task, MeshLaunchStep *step, MeshTask *progress);
