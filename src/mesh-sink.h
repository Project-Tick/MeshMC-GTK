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

typedef struct _MeshNetSink MeshNetSink;

MeshNetSink *mesh_net_sink_for_bytes (void);
gboolean mesh_net_sink_write (MeshNetSink *sink, GBytes *chunk, GCancellable *cancellable, GError **error);
gboolean mesh_net_sink_commit (MeshNetSink *sink, GCancellable *cancellable, GBytes **body, GError **error);
void mesh_net_sink_free (MeshNetSink *sink);

G_DEFINE_AUTOPTR_CLEANUP_FUNC (MeshNetSink, mesh_net_sink_free)

G_END_DECLS
