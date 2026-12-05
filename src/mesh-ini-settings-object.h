#pragma once

#include "mesh-base-instance.h"
#include "mesh-settings-object.h"

G_BEGIN_DECLS

MeshSettings *mesh_ini_settings_new (const gchar *path, GError **error);
gboolean mesh_ini_settings_set_path (MeshSettings *store, const gchar *path, GError **error);
MeshInstanceSettings mesh_settings_instance_backend (MeshSettings *store);

G_END_DECLS
