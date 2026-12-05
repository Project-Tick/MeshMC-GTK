#pragma once

#include "mesh-auth-flow.h"
#include "mesh-account-task.h"

GPtrArray *mesh_msa_steps (const MeshAccountOptions *options, JsonObject *previous);
