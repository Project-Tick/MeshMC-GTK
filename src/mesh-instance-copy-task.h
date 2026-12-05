#pragma once

#include "mesh-instance-task.h"

G_BEGIN_DECLS

MeshInstanceTask *mesh_instance_copy_task_new (const gchar *source, gboolean copy_saves, gboolean keep_playtime);

G_END_DECLS
