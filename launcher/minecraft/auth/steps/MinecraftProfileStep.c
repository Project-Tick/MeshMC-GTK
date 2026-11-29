#include "MinecraftProfileStep.h"

#include "minecraft/auth/flows/AuthFlow.h"

static SoupMessage *
request (MeshAuthFlow *flow, GError **error)
{
  (void) error;
  return mesh_auth_step_bearer (flow, "GET", MESH_MOJANG_SERVICES "/minecraft/profile", NULL);
}

static MeshAuthStepResult
accept (MeshAuthFlow *flow, const MeshAuthReply *reply, GError **error)
{
  if (reply->status == SOUP_STATUS_NOT_FOUND)
    {
      json_object_remove_member (flow->record, "profile");
      return MESH_AUTH_STEP_DONE;
    }
  g_autoptr (JsonObject) response = mesh_auth_step_response (reply, error);
  return response && mesh_auth_parse_profile (flow->record, response, error) ? MESH_AUTH_STEP_DONE : MESH_AUTH_STEP_ERROR;
}

const MeshAuthStep mesh_minecraft_profile_step = { "Fetching the Minecraft profile", request, accept };
