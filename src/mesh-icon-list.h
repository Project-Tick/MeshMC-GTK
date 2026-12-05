#pragma once

#include "mesh-icon.h"
#include "mesh-settings-object.h"

#define MESH_TYPE_ICON_LIST (mesh_icon_list_get_type ())
G_DECLARE_FINAL_TYPE (MeshIconList, mesh_icon_list, MESH, ICON_LIST, GObject)

/* Signals: icon-updated (key), icon-renamed (old key, new key).
 * NULL builtin_paths uses MeshMC's embedded instance icons. Otherwise paths are
 * flat image directories. User files override the corresponding built-in artwork. */
MeshIconList *mesh_icon_list_new (const gchar *const *builtin_paths, const gchar *directory, GdkPaintable *logo, GtkIconTheme *theme, MeshSettings *settings, GError **error);
GListModel *mesh_icon_list_model (MeshIconList *list);
MeshIcon *mesh_icon_list_find (MeshIconList *list, const gchar *key);
GdkPaintable *mesh_icon_list_lookup (MeshIconList *list, const gchar *key, gint size, gint scale);
GdkPaintable *mesh_icon_list_lookup_local (MeshIconList *list, const gchar *key, const gchar *directory, gint size, gint scale);
const gchar *mesh_icon_list_directory (MeshIconList *list);
gboolean mesh_icon_list_set_directory (MeshIconList *list, const gchar *path, GError **error);
gboolean mesh_icon_list_reload (MeshIconList *list, GError **error);
gboolean mesh_icon_list_start_watching (MeshIconList *list, GError **error);
void mesh_icon_list_stop_watching (MeshIconList *list);
void mesh_icon_list_add_theme (MeshIconList *list, const gchar *key);
const gchar *mesh_icon_list_default_key (MeshIconList *list);
void mesh_icon_list_set_default (MeshIconList *list, const gchar *key);
gboolean mesh_icon_list_has_file (MeshIconList *list, const gchar *key);
gboolean mesh_icon_list_rename (MeshIconList *list, const gchar *key, const gchar *new_key, GError **error);
gboolean mesh_icon_list_delete (MeshIconList *list, const gchar *key, GError **error);
/* NULL key preserves the source basename. A named import uses the detected image extension. */
gboolean mesh_icon_list_install (MeshIconList *list, const gchar *source, const gchar *key, GError **error);
gchar *mesh_icon_list_install_unique (MeshIconList *list, const gchar *source, const gchar *key, GError **error);
gboolean mesh_icon_list_save (MeshIconList *list, const gchar *key, const gchar *path, const gchar *format, GError **error);
