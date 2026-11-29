#include "MSAStep.h"

#include "minecraft/auth/flows/AuthFlow.h"

#define MICROSOFT_OAUTH "https://login.microsoftonline.com/consumers/oauth2/v2.0/"
#define MICROSOFT_SCOPE "XboxLive.signin offline_access"

static SoupMessage *
form (const gchar *suffix, gchar *data)
{
  g_autofree gchar *body = data;
  g_autofree gchar *uri = g_strconcat (MICROSOFT_OAUTH, suffix, NULL);
  SoupMessage *message = mesh_auth_step_json ("POST", uri, NULL, NULL);
  gsize length = strlen (body);
  g_autoptr (GBytes) bytes = g_bytes_new_take (g_steal_pointer (&body), length);
  soup_message_set_request_body_from_bytes (message, "application/x-www-form-urlencoded", bytes);
  return message;
}

static SoupMessage *
request_code (MeshAuthFlow *flow, GError **error)
{
  (void) error;
  return form ("devicecode", soup_form_encode ("client_id", flow->client_id, "scope", MICROSOFT_SCOPE, "prompt", "select_account", NULL));
}

static MeshAuthStepResult
accept_code (MeshAuthFlow *flow, const MeshAuthReply *reply, GError **error)
{
  g_autoptr (JsonObject) result = mesh_auth_step_response (reply, error);
  if (!result)
    return MESH_AUTH_STEP_ERROR;
  const gchar *code = mesh_account_json_string (result, "device_code");
  const gchar *user = mesh_account_json_string (result, "user_code");
  const gchar *verify = mesh_account_json_string (result, "verification_uri");
  if (!*code || !*user || !g_str_has_prefix (verify, "https://"))
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "Invalid Microsoft verification code");
      return MESH_AUTH_STEP_ERROR;
    }
  gint64 seconds, interval = 5;
  if (!mesh_json_require_integer (json_object_get_member (result, "expires_in"), "expires_in", 1, 3600, &seconds, error))
    return MESH_AUTH_STEP_ERROR;
  JsonNode *delay = json_object_get_member (result, "interval");
  if (delay && !mesh_json_require_integer (delay, "interval", 1, 120, &interval, error))
    return MESH_AUTH_STEP_ERROR;
  flow->expires_in = seconds;
  flow->poll_interval = interval;
  flow->deadline = g_get_monotonic_time () + seconds * G_USEC_PER_SEC;
  flow->device_code = g_strdup (code);
  flow->user_code = g_strdup (user);
  flow->verification_uri = g_strdup (verify);
  return MESH_AUTH_STEP_DONE;
}

static SoupMessage *
request_token (MeshAuthFlow *flow, GError **error)
{
  if (flow->interactive)
    {
      if (!flow->device_code || g_get_monotonic_time () >= flow->deadline)
        {
          g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_TIMED_OUT, "The Microsoft verification code expired");
          return NULL;
        }
      return form ("token", soup_form_encode ("client_id", flow->client_id,
                                              "grant_type", "urn:ietf:params:oauth:grant-type:device_code",
                                              "device_code", flow->device_code, NULL));
    }
  const gchar *refresh = mesh_account_json_string (mesh_account_json_object (flow->record, "msa"), "refresh_token");
  if (!*refresh)
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_PERMISSION_DENIED, "Sign in again to refresh this Microsoft account");
      return NULL;
    }
  return form ("token", soup_form_encode ("client_id", flow->client_id, "scope", MICROSOFT_SCOPE,
                                          "grant_type", "refresh_token", "refresh_token", refresh, NULL));
}

static MeshAuthStepResult
accept_token (MeshAuthFlow *flow, const MeshAuthReply *reply, GError **error)
{
  g_autoptr (JsonNode) node = mesh_json_parse (reply->body, TRUE, NULL);
  JsonObject *result = node ? mesh_json_require_object (node, "Microsoft token", NULL) : NULL;
  if (SOUP_STATUS_IS_SUCCESSFUL (reply->status))
    {
      if (!result)
        {
          g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "Invalid Microsoft token response");
          return MESH_AUTH_STEP_ERROR;
        }
      return mesh_auth_parse_access (flow->record, "msa", result, error) ? MESH_AUTH_STEP_DONE : MESH_AUTH_STEP_ERROR;
    }

  const gchar *kind = mesh_account_json_string (result, "error");
  if (flow->interactive && (g_str_equal (kind, "authorization_pending") || g_str_equal (kind, "slow_down") || reply->status == 429))
    {
      if (!g_str_equal (kind, "authorization_pending"))
        flow->poll_interval += 5;
      return MESH_AUTH_STEP_WAIT;
    }
  if (g_str_equal (kind, "expired_token") || g_str_equal (kind, "code_expired"))
    g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_TIMED_OUT, "The Microsoft verification code expired");
  else if (g_str_equal (kind, "invalid_grant") || g_str_equal (kind, "authorization_declined") || g_str_equal (kind, "access_denied"))
    g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_PERMISSION_DENIED, "Microsoft authorization was denied or has expired");
  else
    mesh_auth_step_success (reply, error);
  return MESH_AUTH_STEP_ERROR;
}

const MeshAuthStep mesh_msa_device_code_step = { "Requesting Microsoft verification code", request_code, accept_code };
const MeshAuthStep mesh_msa_token_step = { "Signing in to Microsoft", request_token, accept_token };
