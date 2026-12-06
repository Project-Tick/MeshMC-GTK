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

#include "mesh-set-cape-step.h"

#include "mesh-auth-flow.h"

static SoupMessage *
request (MeshAuthFlow *flow, GError **error)
{
  (void) error;
  const gchar *api = MESH_MOJANG_SERVICES "/minecraft/profile/capes/active";
  if (!flow->cape_id || !*flow->cape_id)
    return mesh_auth_step_bearer (flow, "DELETE", api, NULL);
  g_autoptr (JsonObject) body = json_object_new ();
  json_object_set_string_member (body, "capeId", flow->cape_id);
  return mesh_auth_step_bearer (flow, "PUT", api, body);
}

static MeshAuthStepResult
accept (MeshAuthFlow *flow, const MeshAuthReply *reply, GError **error)
{
  (void) flow;
  return mesh_auth_step_success (reply, error) ? MESH_AUTH_STEP_DONE : MESH_AUTH_STEP_ERROR;
}

const MeshAuthStep mesh_set_cape_step = { "Changing the Minecraft cape", request, accept };
