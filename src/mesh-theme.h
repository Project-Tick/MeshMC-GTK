#pragma once

#include <gtk/gtk.h>

G_BEGIN_DECLS

#define MESH_TYPE_THEME_MANAGER (mesh_theme_manager_get_type ())
G_DECLARE_FINAL_TYPE (MeshThemeManager, mesh_theme_manager, MESH, THEME_MANAGER, GObject)

MeshThemeManager *mesh_theme_manager_new (GdkDisplay *display);
GdkPaintable *mesh_theme_manager_lookup_icon (MeshThemeManager *manager, const gchar *name, gint size, gint scale);
GIcon *mesh_theme_manager_icon (MeshThemeManager *manager, const gchar *name);

G_END_DECLS
