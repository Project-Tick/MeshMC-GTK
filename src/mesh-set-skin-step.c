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

#include "mesh-set-skin-step.h"

#include "mesh-auth-flow.h"
#include "mesh-skin-utils.h"

static SoupMessage *
request (MeshAuthFlow *flow, GError **error)
{
  const gchar *api = MESH_MOJANG_SERVICES "/minecraft/profile/skins";
  if (!flow->skin || g_bytes_get_size (flow->skin) == 0)
    return mesh_auth_step_bearer (flow, "DELETE", MESH_MOJANG_SERVICES "/minecraft/profile/skins/active", NULL);

  g_autoptr (GdkPixbuf) skin = mesh_skin_decode (flow->skin, error);
  if (!skin)
    return NULL;
  g_autoptr (SoupMultipart) form = soup_multipart_new ("multipart/form-data");
  soup_multipart_append_form_file (form, "file", "skin.png", "image/png", flow->skin);
  soup_multipart_append_form_string (form, "variant", flow->slim_skin ? "SLIM" : "CLASSIC");

  SoupMessage *message = mesh_auth_step_bearer (flow, "POST", api, NULL);
  SoupMessageHeaders *headers = soup_message_get_request_headers (message);
  g_autoptr (GBytes) payload = NULL;
  soup_multipart_to_message (form, headers, &payload);
  const gchar *header = soup_message_headers_get_one (headers, "Content-Type");
  g_autofree gchar *type = g_strdup (header);
  soup_message_set_request_body_from_bytes (message, type, payload);
  return message;
}

static MeshAuthStepResult
accept (MeshAuthFlow *flow, const MeshAuthReply *reply, GError **error)
{
  (void) flow;
  return mesh_auth_step_success (reply, error) ? MESH_AUTH_STEP_DONE : MESH_AUTH_STEP_ERROR;
}

const MeshAuthStep mesh_set_skin_step = { "Changing the Minecraft skin", request, accept };
