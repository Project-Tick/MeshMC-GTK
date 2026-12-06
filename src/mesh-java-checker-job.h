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

#include "mesh-java-checker.h"

typedef void (*MeshJavaProbeProgress) (guint finished, guint total, gpointer data);

/* Returns results in input order, including invalid probes. A cancelled job returns G_IO_ERROR_CANCELLED. */
void mesh_java_probe_async (const gchar *const *paths, const MeshJavaCheckOptions *defaults, GCancellable *cancellable, MeshJavaProbeProgress progress, gpointer progress_data, GAsyncReadyCallback callback, gpointer data);
GPtrArray *mesh_java_probe_finish (GAsyncResult *result, GError **error);
