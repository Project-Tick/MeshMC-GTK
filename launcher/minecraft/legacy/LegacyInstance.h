#pragma once

#include "BaseInstance.h"
#include "minecraft/WorldList.h"
#include "settings/SettingsObject.h"

G_BEGIN_DECLS

#define MESH_TYPE_LEGACY_INSTANCE (mesh_legacy_instance_get_type ())
G_DECLARE_FINAL_TYPE (MeshLegacyInstance, mesh_legacy_instance, MESH, LEGACY_INSTANCE, MeshInstance)

MeshInstance *mesh_legacy_instance_new (const gchar *root, const gchar *data_root, MeshSettings *settings);
MeshWorldList *mesh_legacy_instance_worlds (MeshLegacyInstance *instance, GError **error);
gchar *mesh_legacy_instance_main_jar (MeshLegacyInstance *instance);
gchar *mesh_legacy_instance_base_jar (MeshLegacyInstance *instance);
gchar *mesh_legacy_instance_runnable_jar (MeshLegacyInstance *instance);

G_END_DECLS
