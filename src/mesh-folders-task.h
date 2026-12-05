#pragma once

#include "mesh-file-system.h"

G_BEGIN_DECLS

gboolean mesh_minecraft_ensure_game_directory (const gchar *directory, GError **error);

G_END_DECLS
