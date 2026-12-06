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
#include "mesh-instance-task.h"

G_BEGIN_DECLS

typedef struct
{
  const gchar *source;
  const gchar *provider;
  const gchar *pack_id;
  const gchar *pack_slug;
  const gchar *pack_name;
  const gchar *version_id;
  const gchar *version_label;
  const gchar *icon_url;
  const gchar *manual_downloads;
  gboolean trusted_source;
  gboolean allow_external_files;
  gboolean include_optional;
} MeshInstanceImportOptions;

MeshInstanceTask *mesh_instance_import_task_new (const MeshInstanceImportOptions *options);

G_END_DECLS
