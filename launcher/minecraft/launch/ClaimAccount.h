#pragma once

#include "launch/LaunchStep.h"
#include "minecraft/auth/AuthSession.h"

G_BEGIN_DECLS

MeshLaunchStep *mesh_claim_account_step_new (MeshAuthSession *session);

G_END_DECLS
