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

#include "mesh-auth-flow.h"

void
mesh_auth_flow_clear (MeshAuthFlow *flow)
{
  g_clear_pointer (&flow->record, json_object_unref);
  g_clear_pointer (&flow->device_code, g_free);
  g_clear_pointer (&flow->user_code, g_free);
  g_clear_pointer (&flow->verification_uri, g_free);
  flow->expires_in = 0;
  flow->deadline = 0;
  flow->poll_interval = 0;
  flow->use_xbox_token_exchange = FALSE;
  flow->use_store_entitlements = FALSE;
}
