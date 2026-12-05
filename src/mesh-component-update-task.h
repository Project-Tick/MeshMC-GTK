#pragma once

#include "mesh-pack-profile.h"

G_BEGIN_DECLS

typedef struct
{
  const gchar *uid;
  const gchar *equals;
  const gchar *suggests;
  guint position;
} MeshComponentRequirement;

#define MESH_TYPE_COMPONENT_UPDATE_TASK (mesh_component_update_task_get_type ())
G_DECLARE_FINAL_TYPE (MeshComponentUpdateTask, mesh_component_update_task, MESH, COMPONENT_UPDATE_TASK, MeshTask)

MeshTask *mesh_component_update_task_new (MeshPackProfile *profile, MeshNetMode mode, gboolean resolve);

G_END_DECLS
