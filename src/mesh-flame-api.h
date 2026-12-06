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
#include "mesh-net-action.h"

G_BEGIN_DECLS

#define MESH_CURSEFORGE_PAGE_SIZE 25

typedef struct _SoupSession SoupSession;

const MeshContentSort *mesh_curseforge_sorts (gsize *length);
gchar *mesh_curseforge_search_uri (const MeshContentSearch *query);
gchar *mesh_curseforge_versions_uri (const MeshContentVersions *query);
gchar *mesh_curseforge_project_uri (const gchar *project);
gchar *mesh_curseforge_description_uri (const gchar *project);
gchar *mesh_curseforge_categories_uri (MeshContentType type);
gchar *mesh_curseforge_project_page_uri (const gchar *project);
gchar *mesh_curseforge_file_uri (const gchar *project, const gchar *file);
gchar *mesh_curseforge_all_files_uri (const gchar *project);
gchar *mesh_curseforge_changelog_uri (const gchar *project, const gchar *file);
gchar *mesh_curseforge_browser_download_uri (const gchar *project, const gchar *file);
gchar *mesh_curseforge_modpack_search_uri (const gchar *term, guint sort, guint offset);
gchar *mesh_curseforge_name_search_uri (const gchar *name, guint limit);
const gchar *mesh_curseforge_fingerprints_uri (void);
const gchar *mesh_curseforge_projects_uri (void);
/* Available with HTTP support. The transport only sends the build key to the HTTPS API host. */
MeshNetAction *mesh_curseforge_get (SoupSession *session, const gchar *uri);
void mesh_curseforge_post_async (SoupSession *session, const gchar *uri, GBytes *body, GCancellable *cancellable, GAsyncReadyCallback callback, gpointer data);
GBytes *mesh_curseforge_post_finish (SoupSession *session, GAsyncResult *result, GError **error);

G_END_DECLS
