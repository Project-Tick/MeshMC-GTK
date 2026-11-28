#pragma once

#include "BaseInstance.h"
#include "settings/SettingsObject.h"

G_BEGIN_DECLS

MeshSettings *mesh_ini_settings_new (const gchar *path, GError **error);
gboolean mesh_ini_settings_set_path (MeshSettings *store, const gchar *path, GError **error);
MeshInstanceSettings mesh_settings_instance_backend (MeshSettings *store);

G_END_DECLS
