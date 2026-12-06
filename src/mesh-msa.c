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

#include "mesh-msa.h"

#include "mesh-entitlements-step.h"
#include "mesh-get-skin-step.h"
#include "mesh-launcher-login-step.h"
#include "mesh-minecraft-profile-create-step.h"
#include "mesh-minecraft-profile-step.h"
#include "mesh-msa-step.h"
#include "mesh-set-cape-step.h"
#include "mesh-set-skin-step.h"
#include "mesh-xbox-authorization-step.h"
#include "mesh-xbox-profile-step.h"
#include "mesh-xbox-user-step.h"

GPtrArray *
mesh_msa_steps (const MeshAccountOptions *options, JsonObject *previous)
{
  GPtrArray *steps = g_ptr_array_new ();
  if (options->operation == MESH_ACCOUNT_LOGIN)
    g_ptr_array_add (steps, (gpointer) &mesh_msa_device_code_step);
  g_ptr_array_add (steps, (gpointer) &mesh_msa_token_step);
  g_ptr_array_add (steps, (gpointer) &mesh_xbox_user_step);
  g_ptr_array_add (steps, (gpointer) &mesh_xbox_authorization_step);
  g_ptr_array_add (steps, (gpointer) &mesh_mojang_authorization_step);
  g_ptr_array_add (steps, (gpointer) &mesh_launcher_login_step);
  g_ptr_array_add (steps, (gpointer) &mesh_xbox_profile_step);
  g_ptr_array_add (steps, (gpointer) &mesh_entitlements_step);
  if (options->operation == MESH_ACCOUNT_CREATE_PROFILE)
    g_ptr_array_add (steps, (gpointer) &mesh_minecraft_profile_create_step);
  if (options->operation == MESH_ACCOUNT_CHANGE_APPEARANCE)
    {
      if (options->skin)
        g_ptr_array_add (steps, (gpointer) &mesh_set_skin_step);
      const gchar *current = mesh_account_json_string (mesh_account_json_object (previous, "profile"), "cape");
      if (options->cape_id && g_strcmp0 (options->cape_id, current) != 0)
        g_ptr_array_add (steps, (gpointer) &mesh_set_cape_step);
    }
  g_ptr_array_add (steps, (gpointer) &mesh_minecraft_profile_step);
  g_ptr_array_add (steps, (gpointer) &mesh_get_skin_step);
  return steps;
}
