#pragma once
#include <gio/gio.h>
G_BEGIN_DECLS
GHashTable *mesh_ftb_private_codes_read (const gchar *path, GError **error);
gboolean mesh_ftb_private_codes_write (const gchar *path, GHashTable *codes, GError **error);
G_END_DECLS
