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

typedef struct
{
  GBytes *body;
  gchar *uri;
  guint http_status;
  gboolean used_local_file;
} MeshNetResponse;

typedef void (*MeshNetProgress) (guint64 received, gint64 total, gpointer data);

#define MESH_TYPE_NET_ACTION (mesh_net_action_get_type ())
G_DECLARE_DERIVABLE_TYPE (MeshNetAction, mesh_net_action, MESH, NET_ACTION, GObject)

struct _MeshNetActionClass
{
  GObjectClass parent_class;
  const gchar *(*name) (MeshNetAction *action);
  void (*run_async) (MeshNetAction *action, GCancellable *cancellable, MeshNetProgress progress, gpointer progress_data, GAsyncReadyCallback callback, gpointer data);
  MeshNetResponse *(*run_finish) (MeshNetAction *action, GAsyncResult *result, GError **error);
};

const gchar *mesh_net_action_name (MeshNetAction *action);
void mesh_net_action_run_async (MeshNetAction *action, GCancellable *cancellable, MeshNetProgress progress, gpointer progress_data, GAsyncReadyCallback callback, gpointer data);
MeshNetResponse *mesh_net_action_run_finish (MeshNetAction *action, GAsyncResult *result, GError **error);
void mesh_net_response_free (MeshNetResponse *response);

G_DEFINE_AUTOPTR_CLEANUP_FUNC (MeshNetResponse, mesh_net_response_free)

G_END_DECLS
