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

#include "mesh-auth-session.h"
#include "mesh-launch-step.h"
#include "mesh-quick-play-target.h"

G_BEGIN_DECLS

typedef enum
{
  MESH_MINECRAFT_LAUNCH_AUTO,
  MESH_MINECRAFT_LAUNCH_LAUNCHER_PART,
  MESH_MINECRAFT_LAUNCH_DIRECT,
  MESH_MINECRAFT_LAUNCH_POLICY_COUNT
} MeshMinecraftLaunchPolicy;

typedef enum
{
  MESH_MINECRAFT_LAUNCH_METHOD_LAUNCHER_PART,
  MESH_MINECRAFT_LAUNCH_METHOD_DIRECT
} MeshMinecraftLaunchMethod;

/* Setting values of the MCLaunchMethod key, indexed by policy. */
const gchar *mesh_minecraft_launch_policy_value (MeshMinecraftLaunchPolicy policy);
/* Parses an MCLaunchMethod setting value; unknown values yield the fallback. */
MeshMinecraftLaunchPolicy mesh_minecraft_launch_policy_parse (const gchar *value, MeshMinecraftLaunchPolicy fallback);
gboolean mesh_minecraft_launch_policy_valid (const gchar *value);
/* Turns a policy into the method this launch uses. Auto picks the launcher part for
 * applet-era instances, instances without a main class, and profiled launches; every
 * other instance launches the game directly. Forced methods are returned unchanged. */
MeshMinecraftLaunchMethod mesh_minecraft_launch_method_resolve (MeshMinecraftLaunchPolicy policy, gboolean applet_era, gboolean has_main_class, gboolean has_applet_class, gboolean profiler_attached);

MeshLaunchStep *mesh_minecraft_process_step_new (MeshAuthSession *session, MeshQuickPlayTarget *target, MeshMinecraftLaunchPolicy policy);

G_END_DECLS
