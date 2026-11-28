#include "settings/OverrideSetting.h"

MeshSetting *
mesh_settings_register_override (MeshSettings *store, MeshSetting *origin, MeshSetting *gate)
{
  g_return_val_if_fail (MESH_IS_SETTING (gate), NULL);
  return mesh_settings_register_link (store, origin, gate, MESH_SETTING_OVERRIDE);
}
