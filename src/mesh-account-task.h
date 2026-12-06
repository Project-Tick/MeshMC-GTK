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

#include "mesh-minecraft-account.h"
#include "mesh-task.h"

#ifdef MESH_MINECRAFT_HTTP
#include <libsoup/soup.h>

G_BEGIN_DECLS

#define MESH_TYPE_ACCOUNT_TASK (mesh_account_task_get_type ())
G_DECLARE_FINAL_TYPE (MeshAccountTask, mesh_account_task, MESH, ACCOUNT_TASK, MeshTask)

typedef enum
{
  MESH_ACCOUNT_LOGIN,
  MESH_ACCOUNT_REFRESH,
  MESH_ACCOUNT_CREATE_PROFILE,
  MESH_ACCOUNT_CHANGE_APPEARANCE
} MeshAccountOperation;

typedef struct
{
  MeshAccountOperation operation;
  const gchar *client_id;
  const gchar *profile_name;
  /* NULL leaves the skin unchanged. Empty bytes explicitly reset it. */
  GBytes *skin;
  gboolean slim_skin;
  const gchar *cape_id;
} MeshAccountOptions;

/* Signals: verification-code (URI, code, expires-in), verification-cleared (). */
MeshTask *mesh_account_task_new (MeshMinecraftAccount *account, SoupSession *session, const MeshAccountOptions *options);

G_END_DECLS
#endif
