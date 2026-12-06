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

#include "mesh-java-version.h"

G_BEGIN_DECLS

typedef enum
{
  MESH_JAVA_CHECK_ERROR,
  MESH_JAVA_CHECK_INVALID_DATA,
  MESH_JAVA_CHECK_VALID
} MeshJavaCheckValidity;

typedef struct
{
  gchar *path;
  gchar *architecture;
  MeshJavaVersion version;
  gchar *vendor;
  gchar *stdout_log;
  gchar *stderr_log;
  gint id;
  MeshJavaCheckValidity validity;
} MeshJavaCheckResult;

typedef struct
{
  const gchar *path;
  const gchar *checker_jar;
  const gchar *launcher_binary_directory;
  const gchar *args;
  gint id;
  gint minimum_memory;
  gint maximum_memory;
  gint permgen;
} MeshJavaCheckOptions;

void mesh_java_check_async (const MeshJavaCheckOptions *options, GCancellable *cancellable, GAsyncReadyCallback callback, gpointer data);
MeshJavaCheckResult *mesh_java_check_finish (GAsyncResult *result, GError **error);
void mesh_java_check_result_free (MeshJavaCheckResult *result);

G_DEFINE_AUTOPTR_CLEANUP_FUNC (MeshJavaCheckResult, mesh_java_check_result_free)

G_END_DECLS
