#include "LauncherLoginStep.h"

#include "minecraft/auth/flows/AuthFlow.h"

static SoupMessage *
request (MeshAuthFlow *flow, GError **error)
{
  (void) error;
  const gchar *uhs = mesh_account_json_string (mesh_account_data_token_extra (flow->record, "xrp-mc"), "uhs");
  const gchar *token = mesh_account_data_token (flow->record, "xrp-mc");
  g_autofree gchar *auth = g_strdup_printf ("XBL3.0 x=%s;%s", uhs, token);
  g_autoptr (JsonObject) body = json_object_new ();
  if (flow->use_xbox_token_exchange)
    {
      json_object_set_string_member (body, "identityToken", auth);
      return mesh_auth_step_json ("POST", MESH_MOJANG_SERVICES "/authentication/login_with_xbox", body, NULL);
    }
  json_object_set_string_member (body, "xtoken", auth);
  json_object_set_string_member (body, "platform", "PC_LAUNCHER");
  return mesh_auth_step_json ("POST", MESH_MOJANG_SERVICES "/launcher/login", body, NULL);
}

static MeshAuthStepResult
accept (MeshAuthFlow *flow, const MeshAuthReply *reply, GError **error)
{
  if (reply->status == SOUP_STATUS_METHOD_NOT_ALLOWED && !flow->use_xbox_token_exchange)
    {
      flow->use_xbox_token_exchange = TRUE;
      return MESH_AUTH_STEP_RETRY;
    }
  g_autoptr (JsonObject) response = mesh_auth_step_response (reply, error);
  return response && mesh_auth_parse_access (flow->record, "ygg", response, error) ? MESH_AUTH_STEP_DONE : MESH_AUTH_STEP_ERROR;
}

const MeshAuthStep mesh_launcher_login_step = { "Signing in to Minecraft services", request, accept };
