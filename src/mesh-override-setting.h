#pragma once

#include "mesh-settings-object.h"

G_BEGIN_DECLS

MeshSetting *mesh_settings_register_override (MeshSettings *store, MeshSetting *origin, MeshSetting *gate);

G_END_DECLS
