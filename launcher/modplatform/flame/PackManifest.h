#pragma once
#include "modplatform/ModDownloadTypes.h"
#include "modplatform/PackContents.h"
G_BEGIN_DECLS
typedef struct
{
  gchar *project;
  gchar *file;
  gboolean required;
} MeshFlameManifestFile;
typedef struct
{
  gchar *name;
  gchar *version;
  gchar *author;
  gchar *overrides;
  GHashTable *components;
  GPtrArray *files;
} MeshFlameManifest;
MeshFlameManifest *mesh_flame_manifest_parse (GBytes *bytes, GError **error);
void mesh_flame_manifest_free (MeshFlameManifest *manifest);
G_DEFINE_AUTOPTR_CLEANUP_FUNC (MeshFlameManifest, mesh_flame_manifest_free)
MeshInstanceTask *mesh_flame_pack_install_new (const gchar *archive, const gchar *project_id, const gchar *version_id, gboolean include_optional, gboolean allow_shipped, gboolean allow_external, const gchar *manual_downloads);
G_END_DECLS
