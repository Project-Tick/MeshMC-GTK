#pragma once
#include "mesh-minecraft-instance.h"

G_BEGIN_DECLS

#define MESH_TYPE_MINECRAFT_UPDATE (mesh_minecraft_update_get_type ())
G_DECLARE_FINAL_TYPE (MeshMinecraftUpdate, mesh_minecraft_update, MESH, MINECRAFT_UPDATE, MeshTask)

MeshTask *mesh_minecraft_update_new (MeshMinecraftInstance *instance, gboolean online);

G_END_DECLS
