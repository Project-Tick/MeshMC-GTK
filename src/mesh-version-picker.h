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

#include "mesh-content-api.h"
#include "mesh-json.h"
#include "mesh-pack-profile.h"

G_BEGIN_DECLS

/* Borrowed from the input array. Accepts an unspecified loader and ranks
 * compatible entries by publish time. Returns NULL when none match. */
JsonObject *mesh_newest_curseforge_file (JsonArray *files, const gchar *loader);
JsonObject *mesh_newest_modrinth_version (JsonArray *versions, const gchar *loader);
const gchar *mesh_instance_mod_loader (MeshPackProfile *profile);

typedef struct _SoupSession SoupSession;

/* Available with HTTP support. Finish returns an owned version object, or
 * NULL without an error when no version matches. */
void mesh_content_latest_async (SoupSession *session, MeshContentProvider provider, const MeshContentVersions *query, const gchar *loader, GCancellable *cancellable, GAsyncReadyCallback callback, gpointer data);
JsonObject *mesh_content_latest_finish (SoupSession *session, GAsyncResult *result, GError **error);

G_END_DECLS
