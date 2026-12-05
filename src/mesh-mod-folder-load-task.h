#pragma once

#include "mesh-mod.h"

G_BEGIN_DECLS

GPtrArray *mesh_mod_folder_load (const gchar *path, gboolean parse_details, GCancellable *cancellable, GError **error);

G_END_DECLS
