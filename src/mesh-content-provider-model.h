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
#include "mesh-mod-download-types.h"
#include <gdk/gdk.h>

G_BEGIN_DECLS

typedef struct _SoupSession SoupSession;

#define MESH_TYPE_CONTENT_PROJECT (mesh_content_project_get_type ())
G_DECLARE_FINAL_TYPE (MeshContentProject, mesh_content_project, MESH, CONTENT_PROJECT, GObject)

typedef struct
{
  const gchar *id;
  const gchar *name;
  const gchar *slug;
  const gchar *description;
  const gchar *authors;
  const gchar *website;
  const gchar *icon;
} MeshContentProjectInfo;

MeshContentProject *mesh_content_project_new (const MeshContentProjectInfo *info);
const MeshContentProjectInfo *mesh_content_project_info (MeshContentProject *project);
gboolean mesh_content_project_installed (MeshContentProject *project);
gboolean mesh_content_project_selected (MeshContentProject *project);
const GPtrArray *mesh_content_project_versions (MeshContentProject *project);
const gchar *mesh_content_project_body (MeshContentProject *project);
GdkTexture *mesh_content_project_icon (MeshContentProject *project);
/* Emits icon-changed on the project when the image is ready. */
void mesh_content_project_load_icon (MeshContentProject *project, SoupSession *session, GCancellable *cancel);

typedef struct
{
  gchar *id;
  gchar *name;
} MeshContentCategory;
void mesh_content_category_free (MeshContentCategory *category);

#define MESH_TYPE_CONTENT_PROVIDER_MODEL (mesh_content_provider_model_get_type ())
G_DECLARE_FINAL_TYPE (MeshContentProviderModel, mesh_content_provider_model, MESH, CONTENT_PROVIDER_MODEL, GObject)

/* Signals: changed (), request-failed (GError). */
MeshContentProviderModel *mesh_content_provider_model_new (SoupSession *session, MeshContentProvider provider, MeshContentType type);
MeshContentProviderModel *mesh_content_provider_model_new_packs (SoupSession *session, MeshContentProvider provider);
GListModel *mesh_content_provider_model_items (MeshContentProviderModel *model);
void mesh_content_provider_model_search (MeshContentProviderModel *model, const MeshContentSearch *query);
void mesh_content_provider_model_search_project (MeshContentProviderModel *model, const gchar *id);
void mesh_content_provider_model_search_project_filtered (MeshContentProviderModel *model, const gchar *id, const MeshContentFilters *filters);
void mesh_content_provider_model_load_icon (MeshContentProviderModel *model, MeshContentProject *project);
void mesh_content_provider_model_fetch_more (MeshContentProviderModel *model);
void mesh_content_provider_model_load_entry (MeshContentProviderModel *model, MeshContentProject *project);
void mesh_content_provider_model_load_categories (MeshContentProviderModel *model);
const GPtrArray *mesh_content_provider_model_categories (MeshContentProviderModel *model);
gboolean mesh_content_provider_model_has_more (MeshContentProviderModel *model);
gboolean mesh_content_provider_model_loading (MeshContentProviderModel *model);
void mesh_content_provider_model_set_installed (MeshContentProviderModel *model, MeshModMetadataIndex *index, gboolean hide);
void mesh_content_provider_model_set_selected (MeshContentProviderModel *model, const gchar *const *names);

const gchar *mesh_content_provider_id (MeshContentProvider provider);
const gchar *mesh_content_provider_name (MeshContentProvider provider);
const MeshContentSort *mesh_content_provider_sorts (MeshContentProvider provider, gsize *length);
gboolean mesh_content_provider_has_extended_filters (MeshContentProvider provider);
MeshDownloadItem *mesh_content_version_download (MeshContentProvider provider, JsonObject *version, const MeshContentProjectInfo *project);

G_END_DECLS
