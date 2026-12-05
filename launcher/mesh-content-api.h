#pragma once

#include "mesh-content-type.h"

G_BEGIN_DECLS

typedef enum
{
  MESH_CONTENT_CURSEFORGE,
  MESH_CONTENT_MODRINTH
} MeshContentProvider;

typedef enum
{
  MESH_CONTENT_SIDE_ANY,
  MESH_CONTENT_SIDE_CLIENT,
  MESH_CONTENT_SIDE_SERVER,
  MESH_CONTENT_SIDE_UNIVERSAL
} MeshContentSide;

typedef struct
{
  const gchar *value;
  const gchar *label;
} MeshContentSort;

typedef struct
{
  const gchar *const *game_versions;
  const gchar *const *loaders;
  const gchar *const *category_ids;
  MeshContentSide side;
  gboolean open_source_only;
} MeshContentFilters;

typedef struct
{
  MeshContentType type;
  const gchar *term;
  MeshContentFilters filters;
  guint sort;
  guint offset;
} MeshContentSearch;

typedef struct
{
  MeshContentType type;
  const gchar *project_id;
  const gchar *const *game_versions;
  const gchar *const *loaders;
} MeshContentVersions;

static inline gboolean
mesh_content_has_values (const gchar *const *values)
{
  return values && values[0];
}

static inline void
mesh_content_append_query (GString *uri, const gchar *parameter, const gchar *value)
{
  g_autofree gchar *encoded = g_uri_escape_string (value ? value : "", NULL, FALSE);
  g_string_append_printf (uri, "%c%s=%s", strchr (uri->str, '?') ? '&' : '?', parameter, encoded);
}

G_END_DECLS
