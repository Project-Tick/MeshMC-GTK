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

#include "mesh-base-version.h"

G_BEGIN_DECLS

#define MESH_TYPE_VERSION_LIST (mesh_version_list_get_type ())
G_DECLARE_DERIVABLE_TYPE (MeshVersionList, mesh_version_list, MESH, VERSION_LIST, GObject)

struct _MeshVersionListClass
{
  GObjectClass parent_class;
  void (*load_async) (MeshVersionList *list, GCancellable *cancellable, GAsyncReadyCallback callback, gpointer data);
  gboolean (*load_finish) (MeshVersionList *list, GAsyncResult *result, GError **error);
  MeshBaseVersion *(*get_recommended) (MeshVersionList *list);
  void (*sort) (MeshVersionList *list);
};

void mesh_version_list_load_async (MeshVersionList *list, GCancellable *cancellable, GAsyncReadyCallback callback, gpointer data);
gboolean mesh_version_list_load_finish (MeshVersionList *list, GAsyncResult *result, GError **error);
gboolean mesh_version_list_is_loaded (MeshVersionList *list);
/* The list model is borrowed. Lookup and recommendation return a new reference. */
GListModel *mesh_version_list_model (MeshVersionList *list);
MeshBaseVersion *mesh_version_list_find (MeshVersionList *list, const gchar *descriptor);
MeshBaseVersion *mesh_version_list_get_recommended (MeshVersionList *list);
void mesh_version_list_replace (MeshVersionList *list, GPtrArray *versions);
void mesh_version_list_sort (MeshVersionList *list);

G_END_DECLS
