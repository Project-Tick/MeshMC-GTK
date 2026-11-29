#include "SetCapeStep.h"

#include "minecraft/auth/flows/AuthFlow.h"

static SoupMessage *
request (MeshAuthFlow *flow, GError **error)
{
  (void) error;
  const gchar *api = MESH_MOJANG_SERVICES "/minecraft/profile/capes/active";
  if (!flow->cape_id || !*flow->cape_id)
    return mesh_auth_step_bearer (flow, "DELETE", api, NULL);
  g_autoptr (JsonObject) body = json_object_new ();
  json_object_set_string_member (body, "capeId", flow->cape_id);
  return mesh_auth_step_bearer (flow, "PUT", api, body);
}

static MeshAuthStepResult
accept (MeshAuthFlow *flow, const MeshAuthReply *reply, GError **error)
{
  (void) flow;
  return mesh_auth_step_success (reply, error) ? MESH_AUTH_STEP_DONE : MESH_AUTH_STEP_ERROR;
}

const MeshAuthStep mesh_set_cape_step = { "Changing the Minecraft cape", request, accept };
