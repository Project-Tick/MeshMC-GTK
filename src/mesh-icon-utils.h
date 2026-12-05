#pragma once

#include <gtk/gtk.h>

void mesh_icon_resources_ensure (void);
gchar *mesh_icon_find_best (const gchar *folder, const gchar *key);
gint mesh_icon_extension_rank (const gchar *filename);
GtkFileFilter *mesh_icon_file_filter (void);
GdkPaintable *mesh_icon_from_file (const gchar *path);
GdkTexture *mesh_icon_texture_from_bytes (GBytes *bytes, GError **error);
gboolean mesh_icon_save_square (GdkPaintable *icon, const gchar *path, const gchar *format, GError **error);
