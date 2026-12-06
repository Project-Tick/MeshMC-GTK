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

#include "mesh-base-instance.h"
#include "mesh-instance-task.h"
#include "mesh-settings-object.h"

G_BEGIN_DECLS

#define MESH_TYPE_INSTANCE_LIST (mesh_instance_list_get_type ())
G_DECLARE_FINAL_TYPE (MeshInstanceList, mesh_instance_list, MESH, INSTANCE_LIST, GObject)

typedef struct
{
  MeshInstance *(*load) (const gchar *type, const gchar *root, MeshSettings *global, MeshSettings *local, gpointer data, GError **error);
  gboolean (*can_update) (MeshInstance *instance, gpointer data);
  void (*reload_profile) (MeshInstance *instance, gpointer data);
  /* Runs on the update worker. Returns an owned native path. */
  gchar *(*find_sidecar) (const gchar *file, gpointer data);
  gpointer data;
  GDestroyNotify destroy;
} MeshInstanceProvider;

/* Signals: instances-changed, groups-changed, instance-changed (MeshInstance), instance-selected (id). */
MeshInstanceList *mesh_instance_list_new (MeshSettings *settings, const gchar *primary, const gchar *group_file, const MeshInstanceProvider *provider, GError **error);
gboolean mesh_instance_list_set_roots (MeshInstanceList *list, const gchar *primary, const gchar *const *additional, GError **error);
const gchar *mesh_instance_list_primary (MeshInstanceList *list);
GPtrArray *mesh_instance_list_roots (MeshInstanceList *list);
gchar **mesh_instance_list_decode_roots (const gchar *text);
gchar *mesh_instance_list_encode_roots (const gchar *const *roots);
GListModel *mesh_instance_list_model (MeshInstanceList *list);
MeshInstance *mesh_instance_list_find (MeshInstanceList *list, const gchar *id);
gboolean mesh_instance_list_reload (MeshInstanceList *list, GError **error);
gboolean mesh_instance_list_save (MeshInstanceList *list, GError **error);
gint64 mesh_instance_list_total_playtime (MeshInstanceList *list);

gchar **mesh_instance_list_groups (MeshInstanceList *list);
const gchar *mesh_instance_list_group (MeshInstanceList *list, const gchar *id);
gboolean mesh_instance_list_set_group (MeshInstanceList *list, const gchar *id, const gchar *group, GError **error);
gboolean mesh_instance_list_remove_group (MeshInstanceList *list, const gchar *group, GError **error);
gboolean mesh_instance_list_is_group_collapsed (MeshInstanceList *list, const gchar *group);
gboolean mesh_instance_list_set_group_collapsed (MeshInstanceList *list, const gchar *group, gboolean collapsed, GError **error);
gboolean mesh_instance_list_delete (MeshInstanceList *list, const gchar *id, GError **error);

gchar *mesh_instance_list_prepare (MeshInstanceList *list, const gchar *target_root, GError **error);
gchar *mesh_instance_list_commit (MeshInstanceList *list, const gchar *staging, const gchar *name, const gchar *group, GError **error);
gboolean mesh_instance_list_discard (MeshInstanceList *list, const gchar *staging, GError **error);
void mesh_instance_list_run_async (MeshInstanceList *list, MeshInstanceTask *task, GCancellable *cancellable, GAsyncReadyCallback callback, gpointer data);
gchar *mesh_instance_list_run_finish (MeshInstanceList *list, GAsyncResult *result, GError **error);

G_END_DECLS
