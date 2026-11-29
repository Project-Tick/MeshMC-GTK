#pragma once

#include "AuthFlow.h"
#include "minecraft/auth/AccountTask.h"

GPtrArray *mesh_msa_steps (const MeshAccountOptions *options, JsonObject *previous);
