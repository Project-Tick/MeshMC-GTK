#pragma once

#include "ui/pages/modplatform/PackBrowserPage.h"

typedef struct
{
  gchar *id, *name, *directory, *description, *authors, *minecraft, *loader_uid, *loader_version, *icon_file;
  GBytes *icon_bytes;
} MeshFtbAppPack;

GPtrArray *mesh_ftba_model_scan (const gchar *app_directory);
MeshInstanceTask *mesh_ftba_pack_install_new (const MeshFtbAppPack *pack);
