#pragma once

#include <gtk/gtk.h>

#define MESH_TYPE_ICON (mesh_icon_get_type())
G_DECLARE_FINAL_TYPE(MeshIcon, mesh_icon, MESH, ICON, GObject)

MeshIcon *mesh_icon_new(const gchar *key, const gchar *name, GdkPaintable *builtin, const gchar *theme_key,
                        GdkPaintable *custom, const gchar *path, const gchar *fingerprint);
const gchar *mesh_icon_key(MeshIcon *icon);
const gchar *mesh_icon_name(MeshIcon *icon);
const gchar *mesh_icon_path(MeshIcon *icon);
const gchar *mesh_icon_fingerprint(MeshIcon *icon);
gboolean mesh_icon_is_builtin(MeshIcon *icon);
GdkPaintable *mesh_icon_paintable(MeshIcon *icon, GtkIconTheme *theme, gint size, gint scale);
