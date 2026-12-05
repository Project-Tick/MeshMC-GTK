#pragma once
#include "mesh-message-level.h"
#include "mesh-task.h"

typedef struct _MeshLaunchTask MeshLaunchTask;

#define MESH_TYPE_LAUNCH_STEP (mesh_launch_step_get_type ())
G_DECLARE_FINAL_TYPE (MeshLaunchStep, mesh_launch_step, MESH, LAUNCH_STEP, MeshTask)

typedef struct
{
  void (*execute) (MeshLaunchStep *step, gpointer data);
  void (*proceed) (MeshLaunchStep *step, gpointer data);
  gboolean (*can_abort) (MeshLaunchStep *step, gpointer data);
  gboolean (*abort) (MeshLaunchStep *step, gpointer data);
  void (*cleanup) (MeshLaunchStep *step, gpointer data);
} MeshLaunchStepOps;

MeshLaunchStep *mesh_launch_step_new (const MeshLaunchStepOps *ops, gpointer data, GDestroyNotify destroy);
MeshLaunchTask *mesh_launch_step_owner (MeshLaunchStep *step);
gboolean mesh_launch_step_bind (MeshLaunchStep *step, MeshLaunchTask *owner);
void mesh_launch_step_proceed (MeshLaunchStep *step);
void mesh_launch_step_cleanup (MeshLaunchStep *step);
void mesh_launch_step_log (MeshLaunchStep *step, MeshLogLevel level, const gchar *text);
void mesh_launch_step_log_lines (MeshLaunchStep *step, MeshLogLevel level, const gchar *const *lines);
/* The owner transitions to waiting until mesh_launch_task_proceed() or abort. */
void mesh_launch_step_ready (MeshLaunchStep *step);
void mesh_launch_step_request_progress (MeshLaunchStep *step, MeshTask *child);
