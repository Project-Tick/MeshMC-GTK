#pragma once
#include "mesh-task.h"

#define MESH_TYPE_SEQUENTIAL_TASK (mesh_sequential_task_get_type ())
G_DECLARE_FINAL_TYPE (MeshSequentialTask, mesh_sequential_task, MESH, SEQUENTIAL_TASK, MeshTask)

MeshSequentialTask *mesh_sequential_task_new (void);
gboolean mesh_sequential_task_add (MeshSequentialTask *sequence, MeshTask *child);
