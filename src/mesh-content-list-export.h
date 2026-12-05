#pragma once
#include <glib.h>

G_BEGIN_DECLS
typedef enum
{
  MESH_LIST_HTML,
  MESH_LIST_MARKDOWN,
  MESH_LIST_TEXT,
  MESH_LIST_JSON,
  MESH_LIST_CSV,
  MESH_LIST_CUSTOM
} MeshListFormat;
typedef enum
{
  MESH_LIST_AUTHORS = 1 << 0,
  MESH_LIST_URL = 1 << 1,
  MESH_LIST_VERSION = 1 << 2,
  MESH_LIST_FILENAME = 1 << 3
} MeshListFields;
typedef struct
{
  const gchar *name;
  const gchar *version;
  const gchar *url;
  const gchar *filename;
  const gchar *mod_id;
  const gchar *const *authors;
} MeshContentListItem;
gchar *mesh_content_list_render (GPtrArray *items, MeshListFormat format, MeshListFields fields);
gchar *mesh_content_list_render_template (GPtrArray *items, const gchar *pattern);
const gchar *mesh_content_list_example (MeshListFormat format);
const gchar *mesh_content_list_extension (MeshListFormat format);
G_END_DECLS
