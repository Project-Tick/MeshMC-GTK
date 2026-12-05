#pragma once
#include "mesh-content-api.h"
#include "mesh-json.h"
G_BEGIN_DECLS
typedef enum
{
  MESH_PACK_UNKNOWN,
  MESH_PACK_RELEASE,
  MESH_PACK_BETA,
  MESH_PACK_ALPHA
} MeshPackRelease;
typedef struct
{
  gchar *id;
  gchar *name;
  gchar *version;
  gchar **minecraft;
  gchar *uri;
  gchar *filename;
  gchar *changelog;
  MeshPackRelease release;
  gboolean changelog_loaded;
} MeshManagedPackVersion;
GPtrArray *mesh_managed_pack_versions_parse (MeshContentProvider provider, GBytes *bytes, GError **error);
gchar *mesh_managed_pack_changelog_parse (GBytes *bytes, GError **error);
gchar *mesh_managed_pack_version_label (const MeshManagedPackVersion *version);
gint mesh_managed_pack_version_find (const GPtrArray *versions, const gchar *value, gboolean by_name);
G_END_DECLS
