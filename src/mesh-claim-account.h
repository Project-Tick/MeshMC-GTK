#pragma once

#include "mesh-auth-session.h"
#include "mesh-launch-step.h"

G_BEGIN_DECLS

MeshLaunchStep *mesh_claim_account_step_new (MeshAuthSession *session);

G_END_DECLS
