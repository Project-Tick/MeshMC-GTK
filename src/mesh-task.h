/*
 * MeshMC - Minecraft Launcher
 * Copyright (C) 2026 Mehmet Samet Duman
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License along
 * with this program; if not, write to the Free Software Foundation, Inc.,
 * 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.
 */

#pragma once

#include <gio/gio.h>

G_BEGIN_DECLS
#define MESH_TYPE_TASK (mesh_task_get_type ())
G_DECLARE_DERIVABLE_TYPE (MeshTask, mesh_task, MESH, TASK, GObject)

typedef enum
{
  MESH_TASK_IDLE,
  MESH_TASK_RUNNING,
  MESH_TASK_SUCCEEDED,
  MESH_TASK_FAILED,
  MESH_TASK_ABORTED
} MeshTaskState;

typedef struct
{
  gchar *id;
  gchar *status;
  gchar *details;
  MeshTaskState state;
  gint64 current;
  gint64 total;
} MeshTaskStepProgress;

struct _MeshTaskClass
{
  GObjectClass parent;
  void (*execute) (MeshTask *task);
  gboolean (*can_abort) (MeshTask *task);
  gboolean (*abort) (MeshTask *task);
};

/* Signals: started, finished, succeeded, failed (GError), progress (int64, int64),
 * status (string), details (string), step-progress (const MeshTaskStepProgress *). */
gboolean mesh_task_start (MeshTask *task);
gboolean mesh_task_can_abort (MeshTask *task);
gboolean mesh_task_abort (MeshTask *task);
MeshTaskState mesh_task_state (MeshTask *task);
const GError *mesh_task_error (MeshTask *task);
GCancellable *mesh_task_cancellable (MeshTask *task);
const gchar *mesh_task_status (MeshTask *task);
const gchar *mesh_task_details (MeshTask *task);
void mesh_task_progress (MeshTask *task, gint64 *current, gint64 *total);
const gchar *mesh_task_id (MeshTask *task);
void mesh_task_set_status (MeshTask *task, const gchar *status);
void mesh_task_set_details (MeshTask *task, const gchar *details);
void mesh_task_set_progress (MeshTask *task, gint64 current, gint64 total);
void mesh_task_report_step (MeshTask *task, MeshTask *child);
/* Publish a transient step. Only running steps are kept for late subscribers. */
void mesh_task_update_step (MeshTask *task, const MeshTaskStepProgress *step);
gboolean mesh_task_has_steps (MeshTask *task);
/* Returns copies in reporting order. Each snapshot has a stable task ID. */
GPtrArray *mesh_task_steps (MeshTask *task);
void mesh_task_add_warning (MeshTask *task, const gchar *message);
gchar **mesh_task_warnings (MeshTask *task);
void mesh_task_succeed (MeshTask *task);
void mesh_task_fail (MeshTask *task, const GError *error);
void mesh_task_fail_message (MeshTask *task, const gchar *message);
void mesh_task_aborted (MeshTask *task);
G_END_DECLS
