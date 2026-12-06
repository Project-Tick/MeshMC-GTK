#pragma once

#include "mesh-account-task.h"
#include "mesh-auth-flow.h"

GPtrArray *mesh_msa_steps (const MeshAccountOptions *options, JsonObject *previous);
