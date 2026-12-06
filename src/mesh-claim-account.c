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

#include "mesh-claim-account.h"

#include "mesh-minecraft-account.h"

typedef struct
{
  MeshAuthSession *session;
  MeshMinecraftAccount *in_use;
} Claim;

static void
release (MeshLaunchStep *step, gpointer data)
{
  (void) step;
  Claim *claim = data;
  if (claim->in_use)
    {
      mesh_minecraft_account_change_use (claim->in_use, FALSE);
      g_clear_object (&claim->in_use);
    }
}

static void
free_claim (gpointer data)
{
  Claim *claim = data;
  release (NULL, claim);
  g_object_unref (claim->session);
  g_free (claim);
}

static void
execute (MeshLaunchStep *step, gpointer data)
{
  Claim *claim = data;
  const MeshAuthSessionData *session = mesh_auth_session_data (claim->session);
  if (session->status == MESH_AUTH_PLAYABLE_ONLINE && !session->demo)
    {
      MeshMinecraftAccount *account = mesh_minecraft_account_from_session (claim->session);
      if (!account || mesh_minecraft_account_state (account) == MESH_ACCOUNT_WORKING)
        {
          mesh_task_fail_message (MESH_TASK (step), "The Minecraft account is unavailable or refreshing");
          return;
        }
      claim->in_use = g_object_ref (account);
      mesh_minecraft_account_change_use (account, TRUE);
    }
  mesh_task_succeed (MESH_TASK (step));
}

MeshLaunchStep *
mesh_claim_account_step_new (MeshAuthSession *session)
{
  Claim *claim = g_new0 (Claim, 1);
  claim->session = g_object_ref (session);
  const MeshLaunchStepOps ops = { .execute = execute, .cleanup = release };
  return mesh_launch_step_new (&ops, claim, free_claim);
}
