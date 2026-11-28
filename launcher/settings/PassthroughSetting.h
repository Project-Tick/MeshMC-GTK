#pragma once

#include "settings/SettingsObject.h"

G_BEGIN_DECLS

MeshSetting *mesh_settings_register_passthrough (MeshSettings *store, MeshSetting *origin, MeshSetting *gate);

G_END_DECLS
