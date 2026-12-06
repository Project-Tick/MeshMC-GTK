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

#include "mesh-http-meta-cache.h"
#include "mesh-json.h"
#include "mesh-mirrors.h"
#include "mesh-mode.h"

typedef struct _SoupSession SoupSession;
typedef struct _MeshMetaSource MeshMetaSource;

MeshMetaSource *mesh_meta_source_new (const gchar *directory, SoupSession *session, MeshHttpCache *cache, MeshMirrors *mirrors, const gchar *const *base_urls);
MeshMetaSource *mesh_meta_source_ref (MeshMetaSource *source);
void mesh_meta_source_unref (MeshMetaSource *source);
G_DEFINE_AUTOPTR_CLEANUP_FUNC (MeshMetaSource, mesh_meta_source_unref)

#define MESH_TYPE_META_ENTITY (mesh_meta_entity_get_type ())
G_DECLARE_FINAL_TYPE (MeshMetaEntity, mesh_meta_entity, MESH, META_ENTITY, GObject)

/* Validate the entire document before changing any model state. */
typedef gboolean (*MeshMetaParse) (GObject *owner, JsonObject *object, gboolean apply, GError **error);

MeshMetaEntity *mesh_meta_entity_new (MeshMetaSource *source, MeshMetaEntity *parent, const gchar *filename, GObject *owner, MeshMetaParse parse);
MeshMetaSource *mesh_meta_entity_source (MeshMetaEntity *entity);
const gchar *mesh_meta_entity_filename (MeshMetaEntity *entity);
const gchar *mesh_meta_entity_sha256 (MeshMetaEntity *entity);
void mesh_meta_entity_set_sha256 (MeshMetaEntity *entity, const gchar *hex);
gboolean mesh_meta_entity_current (MeshMetaEntity *entity);
gboolean mesh_meta_entity_loaded (MeshMetaEntity *entity);
gboolean mesh_meta_entity_loading (MeshMetaEntity *entity);
gboolean mesh_meta_entity_apply (MeshMetaEntity *entity, GBytes *data, GError **error);
gboolean mesh_meta_entity_load_local (MeshMetaEntity *entity, GError **error);
void mesh_meta_entity_load_async (MeshMetaEntity *entity, MeshNetMode mode, GCancellable *cancel, GAsyncReadyCallback callback, gpointer data);
gboolean mesh_meta_entity_load_finish (MeshMetaEntity *entity, GAsyncResult *result, GError **error);
