#pragma once

#include "minecraft/mod/ModMetadataIndex.h"

G_BEGIN_DECLS

typedef struct
{
  MeshModOrigin *origin;
  gchar *replaces_filename;
  gchar *version_type;
  gboolean browser_download_only;
  gboolean replace_existing;
} MeshDownloadItem;

MeshDownloadItem *mesh_download_item_copy (const MeshDownloadItem *item);
void mesh_download_item_free (MeshDownloadItem *item);

G_DEFINE_AUTOPTR_CLEANUP_FUNC (MeshDownloadItem, mesh_download_item_free)

G_END_DECLS
