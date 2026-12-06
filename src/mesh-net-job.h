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

#include "mesh-net-action.h"
#include "mesh-task.h"

G_BEGIN_DECLS

typedef enum
{
  MESH_NET_PART_WAITING,
  MESH_NET_PART_RUNNING,
  MESH_NET_PART_SUCCEEDED,
  MESH_NET_PART_FAILED
} MeshNetPartState;

typedef void (*MeshNetJobProgress) (guint index, MeshNetPartState state, guint attempt, guint64 received, gint64 total, gpointer data);
gchar *mesh_net_transfer_details (guint64 received, gint64 total);
gchar *mesh_net_file_count_details (guint completed, guint total);

/* Run at most six parts at once and retry each failed part up to three times. */
void mesh_net_job_run_async (const gchar *name, GPtrArray *actions, GCancellable *cancellable, MeshNetJobProgress progress, gpointer progress_data, GAsyncReadyCallback callback, gpointer data);
void mesh_net_job_run_with_steps_async (MeshTask *owner, const gchar *name, GPtrArray *actions, GCancellable *cancellable, MeshNetJobProgress progress, gpointer progress_data, GAsyncReadyCallback callback, gpointer data);
GPtrArray *mesh_net_job_run_finish (GAsyncResult *result, GStrv *failed, GError **error);

G_END_DECLS
