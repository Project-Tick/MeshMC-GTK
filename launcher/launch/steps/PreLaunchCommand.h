#pragma once
#include "launch/LaunchStep.h"

MeshLaunchStep *mesh_launch_pre_command_new(const gchar *working_directory);

typedef struct
{
    const gchar *const *argv;
    const gchar *working_directory;
    GBytes *initial_input;
    GBytes *activation_input;
} MeshLaunchProcessOptions;

/* Runs the game's argv with the instance environment. A non-NULL activation payload
 * pauses after the initial payload and sends activation on proceed. */
MeshLaunchStep *mesh_launch_game_process_new(const MeshLaunchProcessOptions *options);

/* Shared implementation used by the two configured command steps. */
MeshLaunchStep *mesh_launch_command_new(const gchar *working_directory, gboolean post_exit);
