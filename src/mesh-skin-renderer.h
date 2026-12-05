#pragma once
#include "mesh-skin-types.h"

typedef struct _MeshSkinRenderer MeshSkinRenderer;
MeshSkinRenderer *mesh_skin_renderer_new (GError **error);
void mesh_skin_renderer_free (MeshSkinRenderer *renderer);
void mesh_skin_renderer_set_textures (MeshSkinRenderer *renderer, GdkPixbuf *skin, GdkPixbuf *cape, MeshSkinModel model);
void mesh_skin_renderer_draw (MeshSkinRenderer *renderer, gint width, gint height, gint scale, gfloat spin, gfloat lift, gfloat distance, const GdkRGBA *background);
