#pragma once

#include <gio/gio.h>

G_BEGIN_DECLS

/* Tables own UTF-8 setting names and values. MeshMC INI files have no section headers. */
GHashTable *mesh_ini_new (void);
GHashTable *mesh_ini_parse (GBytes *bytes, GError **error);
GHashTable *mesh_ini_read (const gchar *path, GError **error);
gboolean mesh_ini_write (GHashTable *values, const gchar *path, GError **error);
gchar *mesh_ini_escape (const gchar *text);
gchar *mesh_ini_unescape (const gchar *text);

G_END_DECLS
