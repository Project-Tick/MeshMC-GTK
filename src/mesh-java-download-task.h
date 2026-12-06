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

#include "mesh-java-runtime.h"
#include "mesh-net-job.h"

typedef enum
{
  MESH_JAVA_DOWNLOAD_MANIFEST,
  MESH_JAVA_DOWNLOAD_ARCHIVE,
  MESH_JAVA_DOWNLOAD_FILES,
  MESH_JAVA_DOWNLOAD_INSTALLING
} MeshJavaDownloadStage;

typedef void (*MeshJavaDownloadProgress) (MeshJavaDownloadStage stage, guint index, MeshNetPartState state, guint64 received, gint64 total, gpointer data);

void mesh_java_download_async (SoupSession *session, const MeshJavaRuntime *runtime, const gchar *destination, GCancellable *cancellable, MeshJavaDownloadProgress progress, gpointer progress_data, GAsyncReadyCallback callback, gpointer data);
/* Returns the installed Java path. A failure preserves an existing installation. */
gchar *mesh_java_download_finish (GAsyncResult *result, GError **error);
