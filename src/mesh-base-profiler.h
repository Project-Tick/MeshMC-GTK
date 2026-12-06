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

#include "mesh-launch-task.h"
#include "mesh-settings-object.h"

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
