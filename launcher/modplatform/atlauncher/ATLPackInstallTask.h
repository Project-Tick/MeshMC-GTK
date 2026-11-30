#pragma once
#include "InstanceTask.h"
G_BEGIN_DECLS
typedef struct
{
  const gchar *pack;
  const gchar *version;
  const gchar *loader_version;
  const gchar *const *optional_mods;
} MeshAtlInstallOptions;
MeshInstanceTask *mesh_atl_install_new (const MeshAtlInstallOptions *options);
G_END_DECLS
