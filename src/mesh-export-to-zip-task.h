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

#include "mesh-zip.h"

G_BEGIN_DECLS

/*
 * Export selected files from directory. extra_files maps ZIP names to GBytes.
 * Progress and completion run on the calling thread's main context.
 */
void mesh_export_zip_async (GFile *output, const gchar *directory, const gchar *const *files, const gchar *prefix, const gchar *const *exclude, GHashTable *extra_files, GCancellable *cancellable, MeshZipProgress progress, gpointer progress_data, GAsyncReadyCallback callback, gpointer user_data);
gboolean mesh_export_zip_finish (GFile *output, GAsyncResult *result, GError **error);

gboolean mesh_instance_export_write (const gchar *output, const gchar *root, const gchar *name, MeshPathFilter exclude, gpointer filter, const MeshZipEntry *icon, GError **error);

G_END_DECLS
