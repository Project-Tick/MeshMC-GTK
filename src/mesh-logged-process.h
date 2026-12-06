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

#include "mesh-message-level.h"

G_BEGIN_DECLS

#define MESH_TYPE_LOGGED_PROCESS (mesh_logged_process_get_type ())
G_DECLARE_FINAL_TYPE (MeshLoggedProcess, mesh_logged_process, MESH, LOGGED_PROCESS, GObject)

typedef enum
{
  MESH_PROCESS_IDLE,
  MESH_PROCESS_STARTING,
  MESH_PROCESS_FAILED_TO_START,
  MESH_PROCESS_RUNNING,
  MESH_PROCESS_FINISHED,
  MESH_PROCESS_CRASHED,
  MESH_PROCESS_ABORTED
} MeshProcessState;

/* Signals: log (string, integer message level) and state-changed (integer state). */
MeshLoggedProcess *mesh_logged_process_new (void);
gboolean mesh_logged_process_start (MeshLoggedProcess *process, const gchar *const *argv, const gchar *directory, const gchar *const *environment, GError **error);
void mesh_logged_process_kill (MeshLoggedProcess *process);
void mesh_logged_process_set_detachable (MeshLoggedProcess *process, gboolean detachable);
MeshProcessState mesh_logged_process_state (MeshLoggedProcess *process);
gint mesh_logged_process_exit_code (MeshLoggedProcess *process);
gint64 mesh_logged_process_id (MeshLoggedProcess *process);
GOutputStream *mesh_logged_process_stdin (MeshLoggedProcess *process);

G_END_DECLS
