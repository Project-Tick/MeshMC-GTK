#pragma once
#include <gio/gio.h>

G_BEGIN_DECLS

gboolean mesh_pack_layout_is_shader (const gchar *path);
gboolean mesh_pack_layout_is_datapack (const gchar *path);

G_END_DECLS
