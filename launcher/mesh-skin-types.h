#pragma once
#include <gtk/gtk.h>

typedef enum
{
  MESH_SKIN_CLASSIC,
  MESH_SKIN_SLIM
} MeshSkinModel;
typedef enum
{
  MESH_SKIN_TEXTURE,
  MESH_CAPE_TEXTURE
} MeshSkinMaterial;

typedef struct
{
  gint x, y, width, height;
  gboolean flip_y, flip_x;
} MeshSkinRectangle;
typedef struct
{
  MeshSkinRectangle left, right, top, bottom, front, back;
  MeshSkinMaterial material;
  gboolean transparent;
} MeshSkinMapping;

#define MESH_TYPE_SKIN_ENTRY (mesh_skin_entry_get_type ())
G_DECLARE_FINAL_TYPE (MeshSkinEntry, mesh_skin_entry, MESH, SKIN_ENTRY, GObject)

MeshSkinEntry *mesh_skin_entry_from_bytes (const gchar *name, const gchar *path, GBytes *bytes, GError **error);
MeshSkinEntry *mesh_skin_entry_builtin (const gchar *name, GError **error);
const gchar *mesh_skin_entry_name (MeshSkinEntry *entry);
const gchar *mesh_skin_entry_path (MeshSkinEntry *entry);
gboolean mesh_skin_entry_is_builtin (MeshSkinEntry *entry);
/* Borrowed, immutable textures and original PNG data. */
GdkPixbuf *mesh_skin_entry_texture (MeshSkinEntry *entry, MeshSkinModel model);
GBytes *mesh_skin_entry_data (MeshSkinEntry *entry, MeshSkinModel model);
const gchar *mesh_skin_entry_id (MeshSkinEntry *entry, MeshSkinModel model);
GdkTexture *mesh_skin_entry_preview (MeshSkinEntry *entry, MeshSkinModel model);
