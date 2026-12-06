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

G_BEGIN_DECLS

typedef enum
{
  MESH_INSTALL_FRESH,
  MESH_INSTALL_ALREADY_INSTALLED,
  MESH_INSTALL_UPDATE,
  MESH_INSTALL_NAME_CONFLICT,
  MESH_INSTALL_FILENAME_CLASH
} MeshInstallStatus;

typedef struct
{
  MeshDownloadItem *item;
  MeshInstallStatus status;
  gchar *reason;
} MeshInstallDecision;

/* Returns owned decisions in the order of the input items. */
GPtrArray *mesh_mod_install_analyze (GPtrArray *items, MeshModMetadataIndex *index);
/* Callers review name and file clashes before passing accepted decisions. */
GPtrArray *mesh_mod_install_plan (GPtrArray *decisions);
const gchar *mesh_mod_install_status_label (MeshInstallStatus status);

G_END_DECLS
