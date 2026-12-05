#pragma once
#include "mesh-skin-types.h"

#define MESH_SKIN_MAX_BYTES (64 * 64 * 4)
#define MESH_CAPE_MAX_BYTES (256 * 128 * 4)

GdkPixbuf *mesh_skin_decode (GBytes *bytes, GError **error);
GdkPixbuf *mesh_cape_decode (GBytes *bytes, GError **error);
gchar *mesh_skin_hash (GdkPixbuf *pixels);
GBytes *mesh_skin_resource (const gchar *group, const gchar *file, GError **error);
GdkPixbuf *mesh_skin_placeholder (const gchar *filename);
