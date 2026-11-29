#pragma once

#include "QuickPlayTarget.h"
#include "launch/LaunchStep.h"
#include "minecraft/auth/AuthSession.h"

G_BEGIN_DECLS

MeshLaunchStep *mesh_minecraft_process_step_new (MeshAuthSession *session, MeshQuickPlayTarget *target, gboolean launcher_part);
MeshLaunchStep *mesh_direct_java_launch_new (MeshAuthSession *session, MeshQuickPlayTarget *target);

G_END_DECLS
