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

#include "mesh-entitlements-step.h"

#include "mesh-auth-flow.h"

static SoupMessage *
request (MeshAuthFlow *flow, GError **error)
{
  (void) error;
  if (flow->use_store_entitlements)
    return mesh_auth_step_bearer (flow, "GET", MESH_MOJANG_SERVICES "/entitlements/mcstore", NULL);
  g_autofree gchar *id = g_uuid_string_random ();
  g_autofree gchar *uri = g_strconcat (MESH_MOJANG_SERVICES "/entitlements/license?requestId=", id, NULL);
  return mesh_auth_step_bearer (flow, "GET", uri, NULL);
}

static MeshAuthStepResult
accept (MeshAuthFlow *flow, const MeshAuthReply *reply, GError **error)
{
  if (reply->status == SOUP_STATUS_METHOD_NOT_ALLOWED && !flow->use_store_entitlements)
    {
      flow->use_store_entitlements = TRUE;
      return MESH_AUTH_STEP_RETRY;
    }
  g_autoptr (JsonObject) response = mesh_auth_step_response (reply, error);
  return response && mesh_auth_parse_entitlements (flow->record, response, error) ? MESH_AUTH_STEP_DONE : MESH_AUTH_STEP_ERROR;
}

const MeshAuthStep mesh_entitlements_step = { "Checking Minecraft ownership", request, accept };
