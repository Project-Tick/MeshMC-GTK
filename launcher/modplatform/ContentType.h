#pragma once

#include <glib.h>

G_BEGIN_DECLS

typedef enum
{
  MESH_CONTENT_MOD,
  MESH_CONTENT_RESOURCE_PACK,
  MESH_CONTENT_SHADER_PACK,
  MESH_CONTENT_DATA_PACK
} MeshContentType;

static inline gboolean
mesh_content_type_uses_loader (MeshContentType type)
{
  return type == MESH_CONTENT_MOD;
}

static inline const gchar *
mesh_content_type_id (MeshContentType type)
{
  static const gchar *const ids[] = { "mod", "resourcepack", "shader", "datapack" };
  return (guint) type < G_N_ELEMENTS (ids) ? ids[type] : ids[0];
}

static inline const gchar *
mesh_content_type_folder (MeshContentType type)
{
  static const gchar *const folders[] = { "mods", "resourcepacks", "shaderpacks", "datapacks" };
  return (guint) type < G_N_ELEMENTS (folders) ? folders[type] : folders[0];
}

static inline const gchar *
mesh_content_type_label (MeshContentType type)
{
  static const gchar *const labels[] = { "Mods", "Resource Packs", "Shader Packs", "Data Packs" };
  return (guint) type < G_N_ELEMENTS (labels) ? labels[type] : labels[0];
}

static inline const gchar *
mesh_content_type_noun (MeshContentType type, gboolean plural)
{
  static const gchar *const singular[] = { "mod", "resource pack", "shader pack", "data pack" };
  static const gchar *const nouns[] = { "mods", "resource packs", "shader packs", "data packs" };
  const guint index = (guint) type < G_N_ELEMENTS (singular) ? (guint) type : MESH_CONTENT_MOD;
  return plural ? nouns[index] : singular[index];
}

G_END_DECLS
