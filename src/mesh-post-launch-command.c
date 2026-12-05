#include "mesh-post-launch-command.h"
#include "mesh-pre-launch-command.h"

MeshLaunchStep *
mesh_launch_post_command_new (const gchar *working_directory)
{
  return mesh_launch_command_new (working_directory, TRUE);
}
