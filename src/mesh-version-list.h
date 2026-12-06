#pragma once
#include "mesh-base-version-list.h"
#include "mesh-version-proxy-model.h"
#include "mesh-version.h"

#define MESH_TYPE_META_VERSION_LIST (mesh_meta_version_list_get_type ())
G_DECLARE_FINAL_TYPE (MeshMetaVersionList, mesh_meta_version_list, MESH, META_VERSION_LIST, MeshVersionList)

MeshMetaVersionList *mesh_meta_version_list_new (MeshMetaSource *source, MeshMetaEntity *parent, const gchar *uid);
MeshMetaEntity *mesh_meta_version_list_entity (MeshMetaVersionList *list);
const gchar *mesh_meta_version_list_uid (MeshMetaVersionList *list);
const gchar *mesh_meta_version_list_name (MeshMetaVersionList *list);
MeshMetaVersion *mesh_meta_version_list_get (MeshMetaVersionList *list, const gchar *version);
MeshVersionProxy *mesh_meta_version_list_proxy (MeshMetaVersionList *list);
void mesh_meta_version_list_set_package (MeshMetaVersionList *list, const gchar *name, const gchar *sha256);
