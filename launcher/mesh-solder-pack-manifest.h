#pragma once
#include "mesh-json.h"
G_BEGIN_DECLS
typedef struct
{
  gchar *name;
  gchar *version;
  gchar *md5;
  gchar *uri;
} MeshSolderMod;
typedef struct
{
  gchar *minecraft;
  GPtrArray *mods;
} MeshSolderBuild;
MeshSolderBuild *mesh_solder_build_parse (GBytes *bytes, GError **error);
void mesh_solder_build_free (MeshSolderBuild *build);
gchar **mesh_solder_versions_parse (GBytes *bytes, gchar **recommended, gchar **latest, GError **error);
G_DEFINE_AUTOPTR_CLEANUP_FUNC (MeshSolderBuild, mesh_solder_build_free)
G_END_DECLS
