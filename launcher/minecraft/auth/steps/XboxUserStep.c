#include "XboxUserStep.h"

#include "minecraft/auth/flows/AuthFlow.h"

static SoupMessage *
request (MeshAuthFlow *flow, GError **error)
{
  (void) error;
  g_autoptr (JsonObject) body = json_object_new ();
  JsonObject *properties = json_object_new ();
  g_autofree gchar *ticket = g_strconcat ("d=", mesh_account_data_token (flow->record, "msa"), NULL);
  json_object_set_string_member (properties, "AuthMethod", "RPS");
  json_object_set_string_member (properties, "SiteName", "user.auth.xboxlive.com");
  json_object_set_string_member (properties, "RpsTicket", ticket);
  json_object_set_object_member (body, "Properties", properties);
  json_object_set_string_member (body, "RelyingParty", "http://auth.xboxlive.com");
  json_object_set_string_member (body, "TokenType", "JWT");
  return mesh_auth_step_json ("POST", "https://user.auth.xboxlive.com/user/authenticate", body, NULL);
}

static MeshAuthStepResult
accept (MeshAuthFlow *flow, const MeshAuthReply *reply, GError **error)
{
  g_autoptr (JsonObject) response = mesh_auth_step_response (reply, error);
  return response && mesh_auth_parse_xbox (flow->record, "utoken", response, error) ? MESH_AUTH_STEP_DONE : MESH_AUTH_STEP_ERROR;
}

const MeshAuthStep mesh_xbox_user_step = { "Signing in to Xbox", request, accept };
