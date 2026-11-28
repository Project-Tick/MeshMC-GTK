#include "settings/PassthroughSetting.h"

MeshSetting *
mesh_settings_register_passthrough (MeshSettings *store, MeshSetting *origin, MeshSetting *gate)
{
  return mesh_settings_register_link (store, origin, gate, MESH_SETTING_PASSTHROUGH);
}
