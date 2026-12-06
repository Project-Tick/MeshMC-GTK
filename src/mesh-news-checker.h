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
#include "mesh-news-entry.h"

typedef struct _SoupSession SoupSession;

#define MESH_TYPE_NEWS_CHECKER (mesh_news_checker_get_type ())
G_DECLARE_FINAL_TYPE (MeshNewsChecker, mesh_news_checker, MESH, NEWS_CHECKER, GObject)

MeshNewsChecker *mesh_news_checker_new (SoupSession *session, const gchar *feed_uri);
GListModel *mesh_news_checker_items (MeshNewsChecker *news);
gboolean mesh_news_checker_loading (MeshNewsChecker *news);
const gchar *mesh_news_checker_error (MeshNewsChecker *news);
/* Signals: news-loaded (), news-loading-failed (message). The previous feed survives failure. */
void mesh_news_checker_reload_async (MeshNewsChecker *news, GCancellable *cancel, GAsyncReadyCallback callback, gpointer data);
gboolean mesh_news_checker_reload_finish (MeshNewsChecker *news, GAsyncResult *result, GError **error);
