#pragma once

#include <gtk/gtk.h>

#define MESH_TYPE_FILE_ICON (mesh_file_icon_get_type ())
G_DECLARE_FINAL_TYPE (MeshFileIcon, mesh_file_icon, MESH, FILE_ICON, GObject)

MeshFileIcon *mesh_file_icon_new (const gchar *path);
MeshFileIcon *mesh_file_icon_new_resource (const gchar *path);
/* Raster sources are decoded to at most 512 px. Scalable sources use the requested box. */
GdkPixbuf *mesh_file_icon_pixels (MeshFileIcon *icon, gint width, gint height);
GdkPixbuf *mesh_icon_fit_pixels (GdkPixbuf *image, gint width, gint height);
GdkPixbuf *mesh_icon_texture_pixels (GdkTexture *texture);
GdkPaintable *mesh_icon_fitted (GdkPaintable *source, gint scale, gint width, gint height);
