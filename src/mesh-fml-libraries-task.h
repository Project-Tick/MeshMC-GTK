#pragma once

#include "mesh-minecraft-instance.h"

#ifdef MESH_MINECRAFT_HTTP
G_BEGIN_DECLS

void mesh_minecraft_queue_fml (MeshMinecraftInstance *instance, MeshLaunchProfile *profile, GPtrArray *downloads);

G_END_DECLS
#endif
