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

#include <gio/gio.h>

G_BEGIN_DECLS

#define MESH_TYPE_AUTH_SESSION (mesh_auth_session_get_type ())
G_DECLARE_FINAL_TYPE (MeshAuthSession, mesh_auth_session, MESH, AUTH_SESSION, GObject)

typedef enum
{
  MESH_AUTH_UNDETERMINED,
  MESH_AUTH_REQUIRES_OAUTH,
  MESH_AUTH_REQUIRES_PASSWORD,
  MESH_AUTH_REQUIRES_PROFILE,
  MESH_AUTH_PLAYABLE_OFFLINE,
  MESH_AUTH_PLAYABLE_ONLINE,
  MESH_AUTH_GONE
} MeshAuthSessionStatus;

typedef struct
{
  MeshAuthSessionStatus status;
  const gchar *client_token;
  const gchar *username;
  const gchar *session;
  const gchar *access_token;
  const gchar *player_name;
  const gchar *uuid;
  const gchar *user_type;
  gboolean server_online;
  gboolean wants_online;
  gboolean demo;
} MeshAuthSessionData;

MeshAuthSession *mesh_auth_session_new (const MeshAuthSessionData *data);
MeshAuthSession *mesh_auth_session_new_demo (const gchar *name);
gboolean mesh_auth_session_make_offline (MeshAuthSession *session, const gchar *name);
const MeshAuthSessionData *mesh_auth_session_data (MeshAuthSession *session);
GHashTable *mesh_auth_session_censor (MeshAuthSession *session);

G_END_DECLS
