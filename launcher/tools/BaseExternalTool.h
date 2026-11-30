#pragma once

#include "settings/SettingsObject.h"

G_BEGIN_DECLS

void mesh_external_tools_register_settings (MeshSettings *settings);
gchar *mesh_external_tool_path (MeshSettings *settings, const gchar *key);
gboolean mesh_external_tool_check_directory (const gchar *path, GError **error);

G_END_DECLS
