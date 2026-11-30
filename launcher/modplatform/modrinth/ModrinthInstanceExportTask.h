#pragma once
#include "modplatform/PackContents.h"
G_BEGIN_DECLS
typedef struct
{
  MeshPackExportOptions pack;
  gboolean include_game_config;
  gboolean include_mod_configs;
  gboolean include_resource_packs;
  gboolean include_shader_packs;
  const gchar *datapacks_path;
} MeshModrinthInstanceExportOptions;
MeshTask *mesh_modrinth_instance_export_new (const MeshModrinthInstanceExportOptions *options);
G_END_DECLS
