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
#include "mesh-net-action.h"
#include "mesh-screenshot.h"

typedef struct _SoupSession SoupSession;

#define MESH_TYPE_IMGUR_ACTION (mesh_imgur_action_get_type ())
G_DECLARE_FINAL_TYPE (MeshImgurAction, mesh_imgur_action, MESH, IMGUR_ACTION, MeshNetAction)

typedef struct
{
  const gchar *base_uri;  /* NULL uses the Imgur v3 API. */
  const gchar *client_id; /* NULL uses MeshMC's public Imgur client ID. */
  const gchar *user_agent;
} MeshImgurOptions;

MeshImgurAction *mesh_imgur_upload_new (SoupSession *session, const MeshImgurOptions *options, MeshScreenshot *shot);
const gchar *mesh_imgur_action_id (MeshImgurAction *action);
const gchar *mesh_imgur_action_delete_hash (MeshImgurAction *action);

/* Shared by the upload and album actions. The array holds MeshScreenshot objects. */
MeshImgurAction *mesh_imgur_action_new_album (SoupSession *session, const MeshImgurOptions *options, GPtrArray *shots);
