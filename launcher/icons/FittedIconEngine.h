#pragma once

#include <gtk/gtk.h>

GdkPixbuf *mesh_icon_fit_pixels (GdkPixbuf *image, gint width, gint height);
GdkPixbuf *mesh_icon_texture_pixels (GdkTexture *texture);
GdkPaintable *mesh_icon_fitted (GdkPaintable *source, gint scale, gint width, gint height);
