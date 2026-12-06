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

#include "mesh-base-profiler.h"
#include "mesh-windows.h"

gint mesh_application_run (gint argc, gchar **argv);
GtkWindow *mesh_application_main (MeshApplication *app, gboolean present);
GtkWindow *mesh_application_open_accounts (MeshApplication *app, GtkWindow *parent, const gchar *id);

MeshTask *mesh_launch_controller_new (MeshApplication *app, const MeshServices *services, MeshInstance *instance, GtkWindow *parent, gboolean online, gboolean demo, MeshMinecraftAccount *account, const gchar *offline_name, MeshQuickPlayTarget *target, MeshProfiler *profiler);
void mesh_launch_controller_kill (MeshTask *task);
