#pragma once
#include "mesh-skin-types.h"

#define MESH_TYPE_SKIN_WIDGET (mesh_skin_widget_get_type ())
G_DECLARE_FINAL_TYPE (MeshSkinWidget, mesh_skin_widget, MESH, SKIN_WIDGET, GtkGLArea)

GtkWidget *mesh_skin_widget_new (void);
void mesh_skin_widget_set_all (MeshSkinWidget *widget, MeshSkinModel model, GdkPixbuf *skin, GdkPixbuf *cape);
void mesh_skin_widget_set_skin (MeshSkinWidget *widget, GdkPixbuf *skin);
void mesh_skin_widget_set_cape (MeshSkinWidget *widget, GdkPixbuf *cape);
void mesh_skin_widget_set_model (MeshSkinWidget *widget, MeshSkinModel model);
void mesh_skin_widget_set_background (MeshSkinWidget *widget, const GdkRGBA *background);
