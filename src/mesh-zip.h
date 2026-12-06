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

#include "mesh-file-system.h"

G_BEGIN_DECLS

typedef struct
{
  const gchar *name;
  const gchar *source;
  GBytes *contents;
  gboolean directory;
  gboolean skip;
} MeshZipEntry;

typedef void (*MeshZipProgress) (const gchar *name, guint done, guint total, gpointer user_data);

typedef enum
{
  MESH_JAR_MOD_ZIP,
  MESH_JAR_MOD_FILE,
  MESH_JAR_MOD_DIRECTORY
} MeshJarModKind;

typedef struct
{
  const gchar *path;
  MeshJarModKind kind;
  gboolean enabled;
} MeshJarMod;

/* Entries and their sources remain owned by the caller. Names use ZIP's '/' separator. */
gboolean mesh_zip_write (const gchar *output, const MeshZipEntry *entries, guint length, GCancellable *cancellable, MeshZipProgress progress, gpointer user_data, GError **error);
gboolean mesh_zip_compress_directory (const gchar *output, const gchar *directory, const gchar *prefix, MeshPathFilter exclude, gpointer user_data, GError **error);
gboolean mesh_zip_compress_directory_with_files (const gchar *output, const gchar *directory, const gchar *prefix, MeshPathFilter exclude, gpointer user_data, const MeshZipEntry *files, guint count, GError **error);

/* Paths are relative to the collection root and sorted with directories visited first. */
GPtrArray *mesh_zip_collect_files (const gchar *directory, MeshPathFilter exclude, gpointer user_data, GError **error);

GPtrArray *mesh_zip_extract_filtered (const gchar *archive_path, const gchar *prefix, const gchar *directory, gint64 limit, GCancellable *cancellable, MeshZipProgress progress, gpointer user_data, MeshPathFilter exclude, gpointer filter_data, GError **error);

/* A negative limit is unlimited. With a limit, the returned list contains files only. */
GPtrArray *mesh_zip_extract (const gchar *archive_path, const gchar *prefix, const gchar *directory, gint64 limit, GCancellable *cancellable, MeshZipProgress progress, gpointer user_data, GError **error);
/* Returns a bounded copy of one regular entry and its optional Unix modification time. */
GBytes *mesh_zip_read_file (const gchar *archive_path, const gchar *name, gsize limit, gint64 *modified, GError **error);
GPtrArray *mesh_zip_list_entries (const gchar *archive_path, GError **error);
gboolean mesh_zip_extract_file (const gchar *archive_path, const gchar *name, const gchar *output, GError **error);
GPtrArray *mesh_zip_find_files (const gchar *archive_path, const gchar *name, const gchar *root, GError **error);
gchar *mesh_zip_find_folder (const gchar *archive_path, const gchar *name, const gchar *root, GError **error);

gboolean mesh_zip_create_modded_jar (const gchar *source, const gchar *output, const MeshJarMod *mods, guint length, GError **error);

G_END_DECLS
