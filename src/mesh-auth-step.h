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

#include "mesh-auth-request.h"
#include "mesh-parsers.h"

G_BEGIN_DECLS

typedef struct _MeshAuthFlow MeshAuthFlow;

typedef enum
{
  MESH_AUTH_STEP_DONE,
  MESH_AUTH_STEP_WAIT,
  MESH_AUTH_STEP_RETRY,
  MESH_AUTH_STEP_ERROR
} MeshAuthStepResult;

typedef struct
{
  const gchar *description;
  SoupMessage *(*request) (MeshAuthFlow *flow, GError **error);
  MeshAuthStepResult (*accept) (MeshAuthFlow *flow, const MeshAuthReply *reply, GError **error);
} MeshAuthStep;

#define MESH_MOJANG_SERVICES "https://api.minecraftservices.com"

SoupMessage *mesh_auth_step_json (const gchar *method, const gchar *uri, JsonObject *body, const gchar *authorization);
SoupMessage *mesh_auth_step_bearer (MeshAuthFlow *flow, const gchar *method, const gchar *uri, JsonObject *body);
gboolean mesh_auth_step_success (const MeshAuthReply *reply, GError **error);
JsonObject *mesh_auth_step_response (const MeshAuthReply *reply, GError **error);

G_END_DECLS
