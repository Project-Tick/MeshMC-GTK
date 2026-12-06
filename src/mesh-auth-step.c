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

#include "mesh-auth-step.h"
#include "mesh-auth-flow.h"

SoupMessage *
mesh_auth_step_json (const gchar *method, const gchar *uri, JsonObject *body, const gchar *authorization)
{
  SoupMessage *message = soup_message_new (method, uri);
  if (!message)
    return NULL;
  SoupMessageHeaders *headers = soup_message_get_request_headers (message);
  soup_message_headers_replace (headers, "Accept", "application/json");
  if (authorization && *authorization)
    soup_message_headers_replace (headers, "Authorization", authorization);
  if (body)
    {
      g_autoptr (JsonNode) node = json_node_new (JSON_NODE_OBJECT);
      json_node_set_object (node, body);
      g_autoptr (GBytes) bytes = mesh_json_to_text (node, FALSE);
      soup_message_set_request_body_from_bytes (message, "application/json", bytes);
    }
  return message;
}

SoupMessage *
mesh_auth_step_bearer (MeshAuthFlow *flow, const gchar *method, const gchar *uri, JsonObject *body)
{
  g_autofree gchar *authorization = g_strconcat ("Bearer ", mesh_account_data_token (flow->record, "ygg"), NULL);
  return mesh_auth_step_json (method, uri, body, authorization);
}

gboolean
mesh_auth_step_success (const MeshAuthReply *reply, GError **error)
{
  if (SOUP_STATUS_IS_SUCCESSFUL (reply->status))
    return TRUE;
  gint code = reply->status == SOUP_STATUS_UNAUTHORIZED || reply->status == SOUP_STATUS_FORBIDDEN ? G_IO_ERROR_PERMISSION_DENIED : G_IO_ERROR_FAILED;
  g_set_error (error, G_IO_ERROR, code, "Authentication service returned HTTP %u", reply->status);
  return FALSE;
}

JsonObject *
mesh_auth_step_response (const MeshAuthReply *reply, GError **error)
{
  if (!mesh_auth_step_success (reply, error))
    return NULL;
  g_autoptr (JsonNode) node = mesh_json_parse (reply->body, TRUE, error);
  JsonObject *object = node ? mesh_json_require_object (node, "Authentication reply", error) : NULL;
  return object ? json_object_ref (object) : NULL;
}
