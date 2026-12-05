#pragma once

#include <gio/gio.h>

G_BEGIN_DECLS

/* Return owned bytes on success or NULL with an error. Empty input stays empty. */
GBytes *mesh_gzip_compress (GBytes *input, GError **error);
GBytes *mesh_gzip_decompress_limited (GBytes *input, gsize limit, GError **error);
GBytes *mesh_gzip_decompress (GBytes *input, GError **error);

G_END_DECLS
