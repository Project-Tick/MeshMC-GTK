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

typedef struct _MeshMojangPackage MeshMojangPackage;

typedef enum
{
  MESH_MOJANG_RAW,
  MESH_MOJANG_LZMA
} MeshMojangCompression;

typedef struct
{
  MeshMojangCompression compression;
  const gchar *uri;
  const gchar *sha1;
  guint64 size;
} MeshMojangFileSource;

typedef struct
{
  const gchar *sha1;
  guint64 size;
  gboolean executable;
  const MeshMojangFileSource *raw;
  const MeshMojangFileSource *lzma;
} MeshMojangPackageFile;

typedef struct
{
  const gchar *path;
  const MeshMojangPackageFile *file;
  const MeshMojangFileSource *source;
} MeshMojangPackageDownload;

typedef struct
{
  const gchar *path;
  gboolean executable;
} MeshMojangExecutableChange;

typedef struct
{
  /* Lists own their records or strings. Link names and targets are a string map. */
  GPtrArray *deletes;
  GPtrArray *remove_directories;
  GPtrArray *create_directories;
  GPtrArray *downloads;
  GHashTable *links;
  GPtrArray *executable_changes;
} MeshMojangUpdate;

MeshMojangPackage *mesh_mojang_package_new (void);
MeshMojangPackage *mesh_mojang_package_parse (GBytes *contents, GError **error);
MeshMojangPackage *mesh_mojang_package_read (const gchar *path, GError **error);
MeshMojangPackage *mesh_mojang_package_inspect (const gchar *directory, GCancellable *cancellable, GError **error);
void mesh_mojang_package_free (MeshMojangPackage *package);

/* Borrowed, read-only collections. Directories include "" for the package root. */
GHashTable *mesh_mojang_package_directories (const MeshMojangPackage *package);
GHashTable *mesh_mojang_package_files (const MeshMojangPackage *package);
GHashTable *mesh_mojang_package_links (const MeshMojangPackage *package);

MeshMojangUpdate *mesh_mojang_update_plan (const MeshMojangPackage *from, const MeshMojangPackage *to, GError **error);
void mesh_mojang_update_free (MeshMojangUpdate *update);

G_DEFINE_AUTOPTR_CLEANUP_FUNC (MeshMojangPackage, mesh_mojang_package_free)
G_DEFINE_AUTOPTR_CLEANUP_FUNC (MeshMojangUpdate, mesh_mojang_update_free)

G_END_DECLS
