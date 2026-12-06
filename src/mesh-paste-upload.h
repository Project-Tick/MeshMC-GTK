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

#include "mesh-json-post.h"

G_BEGIN_DECLS

typedef struct
{
  gchar *id;
  gchar *link;
} MeshPasteResult;

gsize mesh_paste_upload_limit (const gchar *token);
void mesh_paste_upload_async (SoupSession *session, const gchar *text, const gchar *token, const gchar *user_agent, GCancellable *cancellable, MeshNetProgress progress, gpointer progress_data, GAsyncReadyCallback callback, gpointer data);
MeshPasteResult *mesh_paste_upload_finish (SoupSession *session, GAsyncResult *result, GError **error);
void mesh_paste_result_free (MeshPasteResult *result);

G_DEFINE_AUTOPTR_CLEANUP_FUNC (MeshPasteResult, mesh_paste_result_free)

G_END_DECLS
