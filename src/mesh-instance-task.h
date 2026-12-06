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

#include <gio/gio.h>

G_BEGIN_DECLS

#define MESH_TYPE_INSTANCE_TASK (mesh_instance_task_get_type ())
G_DECLARE_DERIVABLE_TYPE (MeshInstanceTask, mesh_instance_task, MESH, INSTANCE_TASK, GObject)

struct _MeshInstanceTaskClass
{
  GObjectClass parent_class;
  gboolean (*execute) (MeshInstanceTask *task, GCancellable *cancellable, GError **error);
};

typedef struct
{
  const gchar *staging_path;
  const gchar *name;
  const gchar *icon;
  const gchar *group;
  const gchar *target_directory;
  const gchar *override_instance;
} MeshInstanceTaskOptions;

void mesh_instance_task_configure (MeshInstanceTask *task, const MeshInstanceTaskOptions *options);
const MeshInstanceTaskOptions *mesh_instance_task_options (MeshInstanceTask *task);
void mesh_instance_task_run_async (MeshInstanceTask *task, GCancellable *cancellable, GAsyncReadyCallback callback, gpointer data);
gboolean mesh_instance_task_run_finish (MeshInstanceTask *task, GAsyncResult *result, GError **error);

typedef enum
{
  MESH_INSTANCE_CONFIG_NONE = 0,
  MESH_INSTANCE_CONFIG_RESET_PLAYTIME = 1 << 0,
  MESH_INSTANCE_CONFIG_KEEP_ARCHIVE_ICON = 1 << 1,
} MeshInstanceConfigFlags;

/* Update the keys the staging task owns, retaining unrelated settings and comments. */
gboolean mesh_instance_task_write_config (MeshInstanceTask *task, const gchar *type, MeshInstanceConfigFlags flags, GError **error);

G_END_DECLS
