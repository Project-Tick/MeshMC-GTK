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

#include <libsoup/soup.h>

#include "mesh-net-action.h"

G_BEGIN_DECLS

typedef struct
{
  const gchar *uri;
  const gchar *user_agent;
  const gchar *curseforge_key;
  const gchar *paste_token;
} MeshJsonPostOptions;

void mesh_http_post_async (SoupSession *session, const MeshJsonPostOptions *options, const gchar *content_type, const gchar *authorization, GBytes *body, GCancellable *cancellable, MeshNetProgress progress, gpointer progress_data, GAsyncReadyCallback callback, gpointer data);
GBytes *mesh_http_post_finish (SoupSession *session, GAsyncResult *result, guint *status, GError **error);

void mesh_json_post_async (SoupSession *session, const MeshJsonPostOptions *options, GBytes *body, GCancellable *cancellable, MeshNetProgress progress, gpointer progress_data, GAsyncReadyCallback callback, gpointer data);
GBytes *mesh_json_post_finish (SoupSession *session, GAsyncResult *result, GError **error);

G_END_DECLS
