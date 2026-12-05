#pragma once
#include <gio/gio.h>
G_BEGIN_DECLS
guint32 mesh_flame_fingerprint_bytes (GBytes *bytes);
gboolean mesh_flame_fingerprint_file (const gchar *path, guint32 *result, GCancellable *cancel, GError **error);
G_END_DECLS
