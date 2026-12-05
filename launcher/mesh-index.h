#pragma once
#include "mesh-base-entity.h"
#include "mesh-version-list.h"

#define MESH_TYPE_META_INDEX (mesh_meta_index_get_type ())
G_DECLARE_FINAL_TYPE (MeshMetaIndex, mesh_meta_index, MESH, META_INDEX, GObject)

MeshMetaIndex *mesh_meta_index_new (MeshMetaSource *source);
MeshMetaEntity *mesh_meta_index_entity (MeshMetaIndex *index);
GListModel *mesh_meta_index_packages (MeshMetaIndex *index);
gboolean mesh_meta_index_has_uid (MeshMetaIndex *index, const gchar *uid);
/* Lookup creates unloaded models that keep their identity when metadata arrives. */
MeshMetaVersionList *mesh_meta_index_get (MeshMetaIndex *index, const gchar *uid);
MeshMetaVersion *mesh_meta_index_get_version (MeshMetaIndex *index, const gchar *uid, const gchar *version);
