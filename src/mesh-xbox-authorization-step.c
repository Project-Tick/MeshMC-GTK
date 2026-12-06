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

#include "mesh-xbox-authorization-step.h"

#include "mesh-auth-flow.h"

static SoupMessage *
request_xsts (MeshAuthFlow *flow, const gchar *party)
{
  g_autoptr (JsonObject) body = json_object_new ();
  JsonObject *properties = json_object_new ();
  JsonArray *tokens = json_array_new ();
  json_array_add_string_element (tokens, mesh_account_data_token (flow->record, "utoken"));
  json_object_set_array_member (properties, "UserTokens", tokens);
  json_object_set_string_member (properties, "SandboxId", "RETAIL");
  json_object_set_object_member (body, "Properties", properties);
  json_object_set_string_member (body, "RelyingParty", party);
  json_object_set_string_member (body, "TokenType", "JWT");
  return mesh_auth_step_json ("POST", "https://xsts.auth.xboxlive.com/xsts/authorize", body, NULL);
}

static SoupMessage *
request_xbox (MeshAuthFlow *flow, GError **error)
{
  (void) error;
  return request_xsts (flow, "http://xboxlive.com");
}

static SoupMessage *
request_mojang (MeshAuthFlow *flow, GError **error)
{
  (void) error;
  return request_xsts (flow, "rp://api.minecraftservices.com/");
}

static MeshAuthStepResult
accept_token (MeshAuthFlow *flow, const MeshAuthReply *reply, const gchar *key, GError **error)
{
  if (!SOUP_STATUS_IS_SUCCESSFUL (reply->status))
    {
      g_autoptr (JsonNode) node = mesh_json_parse (reply->body, TRUE, NULL);
      JsonObject *root = node ? mesh_json_require_object (node, "Xbox error", NULL) : NULL;
      gint64 code = 0;
      if (root && mesh_json_require_integer (json_object_get_member (root, "XErr"), "Xbox error", 0, G_MAXINT64, &code, NULL))
        {
          const gchar *message;
          switch (code)
            {
            case 2148916233:
              message = "The Microsoft account has no Xbox profile";
              break;
            case 2148916235:
              message = "Xbox authentication is unavailable in this account's region";
              break;
            case 2148916238:
              message = "This child account needs permission from an Xbox family organizer";
              break;
            default:
              message = "Xbox authorization failed";
              break;
            }
          g_set_error (error, G_IO_ERROR, G_IO_ERROR_PERMISSION_DENIED, "%s (%" G_GINT64_FORMAT ")", message, code);
          return MESH_AUTH_STEP_ERROR;
        }
    }
  g_autoptr (JsonObject) response = mesh_auth_step_response (reply, error);
  return response && mesh_auth_parse_xbox (flow->record, key, response, error) ? MESH_AUTH_STEP_DONE : MESH_AUTH_STEP_ERROR;
}

static MeshAuthStepResult
accept_xbox (MeshAuthFlow *flow, const MeshAuthReply *reply, GError **error)
{
  return accept_token (flow, reply, "xrp-main", error);
}

static MeshAuthStepResult
accept_mojang (MeshAuthFlow *flow, const MeshAuthReply *reply, GError **error)
{
  return accept_token (flow, reply, "xrp-mc", error);
}

const MeshAuthStep mesh_xbox_authorization_step = { "Authorizing Xbox services", request_xbox, accept_xbox };
const MeshAuthStep mesh_mojang_authorization_step = { "Authorizing Minecraft services", request_mojang, accept_mojang };
