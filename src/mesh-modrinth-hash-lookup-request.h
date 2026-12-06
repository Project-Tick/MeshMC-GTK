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

#include "mesh-json.h"
#include "mesh-net-action.h"

G_BEGIN_DECLS

typedef struct _SoupSession SoupSession;

/* The array has one entry per digest in request order. Each entry is an
 * owned file object or NULL if the digest was not found. */
GPtrArray *mesh_modrinth_hash_lookup_parse (GBytes *body, const gchar *const *hashes, GError **error);
void mesh_modrinth_hash_lookup_async (SoupSession *session, const gchar *const *hashes, GCancellable *cancellable, MeshNetProgress progress, gpointer progress_data, GAsyncReadyCallback callback, gpointer data);
GPtrArray *mesh_modrinth_hash_lookup_finish (SoupSession *session, GAsyncResult *result, GError **error);

G_END_DECLS
