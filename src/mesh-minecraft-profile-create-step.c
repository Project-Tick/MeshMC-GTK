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

#include "mesh-minecraft-profile-create-step.h"

#include "mesh-auth-flow.h"

static SoupMessage *
request (MeshAuthFlow *flow, GError **error)
{
  if (!flow->profile_name || !*flow->profile_name)
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT, "A Minecraft profile name is required");
      return NULL;
    }
  g_autoptr (JsonObject) body = json_object_new ();
  json_object_set_string_member (body, "profileName", flow->profile_name);
  return mesh_auth_step_bearer (flow, "POST", MESH_MOJANG_SERVICES "/minecraft/profile", body);
}

static MeshAuthStepResult
accept (MeshAuthFlow *flow, const MeshAuthReply *reply, GError **error)
{
  (void) flow;
  if (!SOUP_STATUS_IS_SUCCESSFUL (reply->status))
    {
      g_autoptr (JsonNode) node = mesh_json_parse (reply->body, TRUE, NULL);
      JsonObject *object = node ? mesh_json_require_object (node, "Profile registration", NULL) : NULL;
      if (g_str_equal (mesh_account_json_string (mesh_account_json_object (object, "details"), "status"), "ALREADY_REGISTERED"))
        return MESH_AUTH_STEP_DONE;
    }
  return mesh_auth_step_success (reply, error) ? MESH_AUTH_STEP_DONE : MESH_AUTH_STEP_ERROR;
}

const MeshAuthStep mesh_minecraft_profile_create_step = { "Creating the Minecraft profile", request, accept };
