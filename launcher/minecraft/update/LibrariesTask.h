#pragma once

#include "minecraft/MinecraftInstance.h"

#ifdef MESH_MINECRAFT_HTTP
G_BEGIN_DECLS

GPtrArray *mesh_minecraft_library_downloads (MeshMinecraftInstance *instance, MeshLaunchProfile *profile, GError **error);

G_END_DECLS
#endif
