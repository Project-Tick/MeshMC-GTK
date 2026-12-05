#include "mesh-launcher-part-launch.h"

MeshLaunchStep *
mesh_launcher_part_launch_new (MeshAuthSession *session, MeshQuickPlayTarget *target)
{
  return mesh_minecraft_process_step_new (session, target, TRUE);
}
