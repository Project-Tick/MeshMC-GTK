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

#include <gtk/gtk.h>

#include "mesh-java-checker.h"

G_BEGIN_DECLS

gboolean mesh_java_check_jvm_args (const gchar *args, GtkWindow *parent);
void mesh_java_show_check_result (GtkWindow *parent, const MeshJavaCheckResult *result, gboolean with_arguments);
void mesh_java_test_async (GtkWindow *parent, const MeshJavaCheckOptions *options, GCancellable *cancellable, GAsyncReadyCallback callback, gpointer data);
MeshJavaCheckResult *mesh_java_test_finish (GAsyncResult *result, GError **error);

G_END_DECLS
