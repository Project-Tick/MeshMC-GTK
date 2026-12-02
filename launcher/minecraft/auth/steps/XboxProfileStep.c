#include "XboxProfileStep.h"

#include "minecraft/auth/flows/AuthFlow.h"

static SoupMessage *
request (MeshAuthFlow *flow, GError **error)
{
  (void) error;
  const gchar *uhs = mesh_account_json_string (mesh_account_data_token_extra (flow->record, "utoken"), "uhs");
  g_autofree gchar *auth = g_strdup_printf ("XBL3.0 x=%s;%s", uhs, mesh_account_data_token (flow->record, "xrp-main"));
  SoupMessage *message = mesh_auth_step_json ("GET", "https://profile.xboxlive.com/users/me/profile/settings?settings=Gamertag,GameDisplayName,GameDisplayPicRaw",
                                              NULL, auth);
  soup_message_headers_replace (soup_message_get_request_headers (message), "x-xbl-contract-version", "3");
  return message;
}

static MeshAuthStepResult
accept (MeshAuthFlow *flow, const MeshAuthReply *reply, GError **error)
{
  (void) flow;
  /* The launcher already has the Xbox identity from the XSTS response. */
  if (reply->status == SOUP_STATUS_METHOD_NOT_ALLOWED)
    return MESH_AUTH_STEP_DONE;
  return mesh_auth_step_success (reply, error) ? MESH_AUTH_STEP_DONE : MESH_AUTH_STEP_ERROR;
}

const MeshAuthStep mesh_xbox_profile_step = { "Fetching the Xbox profile", request, accept };
