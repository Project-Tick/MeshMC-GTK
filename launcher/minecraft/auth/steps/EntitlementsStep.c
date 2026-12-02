#include "EntitlementsStep.h"

#include "minecraft/auth/flows/AuthFlow.h"

static SoupMessage *
request (MeshAuthFlow *flow, GError **error)
{
  (void) error;
  if (flow->use_store_entitlements)
    return mesh_auth_step_bearer (flow, "GET", MESH_MOJANG_SERVICES "/entitlements/mcstore", NULL);
  g_autofree gchar *id = g_uuid_string_random ();
  g_autofree gchar *uri = g_strconcat (MESH_MOJANG_SERVICES "/entitlements/license?requestId=", id, NULL);
  return mesh_auth_step_bearer (flow, "GET", uri, NULL);
}

static MeshAuthStepResult
accept (MeshAuthFlow *flow, const MeshAuthReply *reply, GError **error)
{
  if (reply->status == SOUP_STATUS_METHOD_NOT_ALLOWED && !flow->use_store_entitlements)
    {
      flow->use_store_entitlements = TRUE;
      return MESH_AUTH_STEP_RETRY;
    }
  g_autoptr (JsonObject) response = mesh_auth_step_response (reply, error);
  return response && mesh_auth_parse_entitlements (flow->record, response, error) ? MESH_AUTH_STEP_DONE : MESH_AUTH_STEP_ERROR;
}

const MeshAuthStep mesh_entitlements_step = { "Checking Minecraft ownership", request, accept };
