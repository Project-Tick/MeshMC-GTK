#include "MinecraftProfileCreateStep.h"

#include "minecraft/auth/flows/AuthFlow.h"

static SoupMessage *
request (MeshAuthFlow *flow, GError **error)
{
  if (!flow->profile_name || !*flow->profile_name)
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT, "A Minecraft profile name is required");
      return NULL;
    }
  g_autoptr (JsonObject) body = json_object_new ();
  json_object_set_string_member (body, "profileName", flow->profile_name);
  return mesh_auth_step_bearer (flow, "POST", MESH_MOJANG_SERVICES "/minecraft/profile", body);
}

static MeshAuthStepResult
accept (MeshAuthFlow *flow, const MeshAuthReply *reply, GError **error)
{
  (void) flow;
  if (!SOUP_STATUS_IS_SUCCESSFUL (reply->status))
    {
      g_autoptr (JsonNode) node = mesh_json_parse (reply->body, TRUE, NULL);
      JsonObject *object = node ? mesh_json_require_object (node, "Profile registration", NULL) : NULL;
      if (g_str_equal (mesh_account_json_string (mesh_account_json_object (object, "details"), "status"), "ALREADY_REGISTERED"))
        return MESH_AUTH_STEP_DONE;
    }
  return mesh_auth_step_success (reply, error) ? MESH_AUTH_STEP_DONE : MESH_AUTH_STEP_ERROR;
}

const MeshAuthStep mesh_minecraft_profile_create_step = { "Creating the Minecraft profile", request, accept };
