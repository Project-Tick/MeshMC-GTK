#pragma once
#include "launch/LaunchStep.h"

MeshLaunchStep *mesh_launch_text_step_new (const gchar *const *lines, MeshLogLevel level);
MeshLaunchStep *mesh_launch_text_line_step_new (const gchar *line, MeshLogLevel level);
