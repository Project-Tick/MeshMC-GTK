#include "mesh-minecraft-load-and-check.h"
#include "mesh-minecraft-update.h"

MeshTask *
mesh_minecraft_load_and_check_new (MeshMinecraftInstance *instance)
{
  return mesh_minecraft_update_new (instance, FALSE);
}
