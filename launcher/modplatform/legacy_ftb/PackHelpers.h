#pragma once
#include <gio/gio.h>
G_BEGIN_DECLS
typedef enum
{
  MESH_FTB_PUBLIC,
  MESH_FTB_THIRD_PARTY,
  MESH_FTB_PRIVATE
} MeshFtbPackType;
typedef struct
{
  gchar *name;
  gchar *description;
  gchar *author;
  gchar **old_versions;
  gchar *version;
  gchar *minecraft;
  gchar *mods;
  gchar *logo;
  gchar *directory;
  gchar *file;
  gchar *code;
  gboolean broken;
  gboolean bugged;
  MeshFtbPackType type;
} MeshFtbPack;
void mesh_ftb_pack_free (MeshFtbPack *pack);
G_DEFINE_AUTOPTR_CLEANUP_FUNC (MeshFtbPack, mesh_ftb_pack_free)
G_END_DECLS
