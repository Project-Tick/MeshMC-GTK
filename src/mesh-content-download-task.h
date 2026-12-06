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

#include "mesh-mod-download-types.h"
#include "mesh-mod-folder-model.h"
#include "mesh-task.h"

G_BEGIN_DECLS

typedef struct _SoupSession SoupSession;

/* Copies MeshDownloadItem entries. Each verified file is committed individually
 * and the folder is refreshed when the task finishes, including after cancellation. */
MeshTask *mesh_content_download_task_new (SoupSession *session, MeshModFolder *folder, GPtrArray *items);

/* Local copies come from the browser and use the same verification and commit path. */
MeshTask *mesh_content_download_task_new_manual (SoupSession *session, MeshModFolder *folder, GPtrArray *items, GHashTable *local_files);

G_END_DECLS
