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

#include "mesh-auth-step.h"

struct _MeshAuthFlow
{
  JsonObject *record;
  const gchar *client_id;
  const gchar *profile_name;
  GBytes *skin;
  const gchar *cape_id;
  gboolean slim_skin;
  gboolean interactive;
  gboolean use_xbox_token_exchange;
  gboolean use_store_entitlements;
  gchar *device_code;
  gchar *user_code;
  gchar *verification_uri;
  guint expires_in;
  guint poll_interval;
  gint64 deadline;
};

void mesh_auth_flow_clear (MeshAuthFlow *flow);
