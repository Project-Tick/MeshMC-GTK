#pragma once
#include "mesh-instance-task.h"
#include "mesh-json.h"
G_BEGIN_DECLS
typedef struct
{
  const gchar *pack;
  const gchar *version;
  const gchar *loader_version;
  const gchar *const *optional_mods;
  JsonObject *manifest;
} MeshAtlInstallOptions;
gchar *mesh_atl_manifest_uri (const gchar *pack, const gchar *version);
MeshInstanceTask *mesh_atl_install_new (const MeshAtlInstallOptions *options);
G_END_DECLS
