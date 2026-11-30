#pragma once

#include "settings/SettingsObject.h"

G_BEGIN_DECLS

void mesh_mcedit_register_settings (MeshSettings *settings);
gboolean mesh_mcedit_check (const gchar *path, GError **error);
gchar *mesh_mcedit_program_path (const gchar *path, GError **error);
gboolean mesh_mcedit_open_world (MeshSettings *settings, const gchar *world, GError **error);

G_END_DECLS
