#pragma once

#include <gio/gio.h>

G_BEGIN_DECLS

gchar *mesh_pack_contents_path (const gchar *root);
gchar *mesh_pack_contents_normalize (const gchar *path);
GPtrArray *mesh_pack_contents_read (const gchar *root, GError **error);
gboolean mesh_pack_contents_write (const gchar *root, GPtrArray *paths, GError **error);
GPtrArray *mesh_pack_contents_stale (GPtrArray *previous, GPtrArray *incoming);
gchar *mesh_pack_contents_canonical (const gchar *path);

G_END_DECLS
