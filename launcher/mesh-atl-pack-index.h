#pragma once
#include "mesh-json.h"
G_BEGIN_DECLS
typedef struct
{
  gint64 id;
  gint64 position;
  gchar *name;
  gchar *safe_name;
  gchar *description;
  GPtrArray *versions;
  gboolean private_pack;
  gboolean system;
} MeshAtlPack;
typedef struct
{
  gchar *name;
  gchar *minecraft;
} MeshAtlVersion;
MeshAtlPack *mesh_atl_index_parse_pack (JsonObject *object, GError **error);
void mesh_atl_pack_free (MeshAtlPack *pack);
G_DEFINE_AUTOPTR_CLEANUP_FUNC (MeshAtlPack, mesh_atl_pack_free)
G_END_DECLS
