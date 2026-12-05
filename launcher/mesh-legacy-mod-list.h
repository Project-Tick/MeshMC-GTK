#pragma once

#include <gio/gio.h>

G_BEGIN_DECLS

GPtrArray *mesh_legacy_mod_list_read (const gchar *directory, const gchar *order_file, GError **error);

G_END_DECLS
