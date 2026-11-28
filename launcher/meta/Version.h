#pragma once
#include "BaseEntity.h"
#include "BaseVersion.h"
#include "minecraft/VersionFile.h"

#define MESH_TYPE_META_VERSION (mesh_meta_version_get_type())
G_DECLARE_FINAL_TYPE(MeshMetaVersion, mesh_meta_version, MESH, META_VERSION, MeshBaseVersion)

MeshMetaVersion *mesh_meta_version_new(MeshMetaSource *source, MeshMetaEntity *parent,
                                       const gchar *uid, const gchar *version);
MeshMetaEntity *mesh_meta_version_entity(MeshMetaVersion *version);
const gchar *mesh_meta_version_uid(MeshMetaVersion *version);
gint64 mesh_meta_version_released(MeshMetaVersion *version);
gboolean mesh_meta_version_recommended(MeshMetaVersion *version);
gboolean mesh_meta_version_volatile(MeshMetaVersion *version);
GPtrArray *mesh_meta_version_requires(MeshMetaVersion *version);
GPtrArray *mesh_meta_version_conflicts(MeshMetaVersion *version);
MeshVersionFile *mesh_meta_version_file(MeshMetaVersion *version);
void mesh_meta_version_apply_listing(MeshMetaVersion *version, const MeshMetaVersionInfo *info);
