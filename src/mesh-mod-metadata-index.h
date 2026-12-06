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
  gchar *filename;
  gchar *platform;
  gchar *project_id;
  gchar *version_id;
  gchar *name;
  gchar *slug;
  gchar *side;
  gchar *download_url;
  gchar *version_number;
  gchar *sha1;
  gchar *hash_format;
  gchar *hash;
  gint64 file_size;
  gboolean dependency;
  GDateTime *installed_at;
} MeshModOrigin;

MeshModOrigin *mesh_mod_origin_copy (const MeshModOrigin *origin);
void mesh_mod_origin_free (MeshModOrigin *origin);

#define MESH_TYPE_MOD_METADATA_INDEX (mesh_mod_metadata_index_get_type ())
G_DECLARE_FINAL_TYPE (MeshModMetadataIndex, mesh_mod_metadata_index, MESH, MOD_METADATA_INDEX, GObject)

MeshModMetadataIndex *mesh_mod_metadata_index_new (const gchar *folder);
const gchar *mesh_mod_metadata_index_directory (MeshModMetadataIndex *index);
gboolean mesh_mod_metadata_index_load (MeshModMetadataIndex *index, GError **error);
MeshModOrigin *mesh_mod_metadata_index_get (MeshModMetadataIndex *index, const gchar *filename);
GPtrArray *mesh_mod_metadata_index_all (MeshModMetadataIndex *index);
MeshModOrigin *mesh_mod_metadata_index_find_project (MeshModMetadataIndex *index, const gchar *platform, const gchar *project_id);
MeshModOrigin *mesh_mod_metadata_index_find_name (MeshModMetadataIndex *index, const gchar *normalized_name);
MeshModOrigin *mesh_mod_metadata_index_find_sha1 (MeshModMetadataIndex *index, const gchar *sha1);
gchar *mesh_mod_metadata_index_discover_sidecar (MeshModMetadataIndex *index, const gchar *filename);
gchar *mesh_mod_metadata_index_sidecar (MeshModMetadataIndex *index, const gchar *filename);
gboolean mesh_mod_metadata_index_put (MeshModMetadataIndex *index, const MeshModOrigin *origin, GError **error);
gboolean mesh_mod_metadata_index_remove (MeshModMetadataIndex *index, const gchar *filename, GError **error);
gboolean mesh_mod_metadata_index_rename (MeshModMetadataIndex *index, const gchar *old_name, const gchar *new_name, GError **error);
gchar *mesh_mod_canonical_filename (const gchar *filename);
gchar *mesh_mod_normalize_name (const gchar *name);

G_DEFINE_AUTOPTR_CLEANUP_FUNC (MeshModOrigin, mesh_mod_origin_free)

G_END_DECLS
