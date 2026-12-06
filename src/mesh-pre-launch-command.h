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
#include "mesh-launch-step.h"

MeshLaunchStep *mesh_launch_pre_command_new (const gchar *working_directory);

typedef struct
{
  const gchar *const *argv;
  const gchar *working_directory;
  GBytes *initial_input;
  GBytes *activation_input;
} MeshLaunchProcessOptions;

/* Runs the game's argv with the instance environment. A non-NULL activation payload
 * pauses after the initial payload and sends activation on proceed. */
MeshLaunchStep *mesh_launch_game_process_new (const MeshLaunchProcessOptions *options);

/* Builds the process data when the launch step runs, after Java and metadata checks. */
typedef gboolean (*MeshLaunchProcessPrepare) (MeshLaunchStep *step, gpointer data, GStrv *argv, gchar **working_directory, GBytes **initial_input, GBytes **activation_input, GError **error);
MeshLaunchStep *mesh_launch_game_process_deferred_new (MeshLaunchProcessPrepare prepare, gpointer data, GDestroyNotify destroy);

/* Shared implementation used by the two configured command steps. */
MeshLaunchStep *mesh_launch_command_new (const gchar *working_directory, gboolean post_exit);
