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

#include "mesh-base-instance.h"
#include "mesh-java-checker.h"
#include "mesh-launch-step.h"
#include "mesh-log-model.h"

#define MESH_TYPE_LAUNCH_TASK (mesh_launch_task_get_type ())
G_DECLARE_FINAL_TYPE (MeshLaunchTask, mesh_launch_task, MESH, LAUNCH_TASK, MeshTask)

/* Signals: ready-for-launch (), request-progress (MeshTask), request-logging (). */
MeshLaunchTask *mesh_launch_task_new (MeshInstance *instance);
gboolean mesh_launch_task_append (MeshLaunchTask *task, MeshLaunchStep *step);
gboolean mesh_launch_task_prepend (MeshLaunchTask *task, MeshLaunchStep *step);
const MeshJavaCheckResult *mesh_launch_task_java (MeshLaunchTask *task);
void mesh_launch_task_set_java (MeshLaunchTask *task, MeshJavaCheckResult *java);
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
/* Object data key set by mesh_profiler_attach() while the task is still idle. */
#define MESH_LAUNCH_TASK_PROFILER_DATA "mesh-profiler"
gboolean mesh_launch_task_has_profiler (MeshLaunchTask *task);
gboolean mesh_launch_task_waiting (MeshLaunchTask *task);
void mesh_launch_task_proceed (MeshLaunchTask *task);
void mesh_launch_task_wait (MeshLaunchTask *task, MeshLaunchStep *step, MeshTask *progress);
