#pragma once

#include "mesh-instance-task.h"
#include "mesh-legacy-instance.h"

G_BEGIN_DECLS

#define MESH_TYPE_LEGACY_UPGRADE_TASK (mesh_legacy_upgrade_task_get_type ())
G_DECLARE_FINAL_TYPE (MeshLegacyUpgradeTask, mesh_legacy_upgrade_task, MESH, LEGACY_UPGRADE_TASK, MeshInstanceTask)

MeshInstanceTask *mesh_legacy_upgrade_task_new (MeshLegacyInstance *instance);

G_END_DECLS
