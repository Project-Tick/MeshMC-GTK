#pragma once
#include "SkinTypes.h"

typedef struct _MeshSkinRenderer MeshSkinRenderer;
MeshSkinRenderer *mesh_skin_renderer_new(GError **error);
void mesh_skin_renderer_free(MeshSkinRenderer *renderer);
void mesh_skin_renderer_set_textures(MeshSkinRenderer *renderer, GdkPixbuf *skin, GdkPixbuf *cape, MeshSkinModel model);
void mesh_skin_renderer_draw(MeshSkinRenderer *renderer, gint width, gint height, gint scale,
                             float spin, float lift, float distance, const GdkRGBA *background);
