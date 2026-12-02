#include "SetSkinStep.h"

#include "minecraft/auth/flows/AuthFlow.h"
#include "skins/SkinUtils.h"

static SoupMessage *
request (MeshAuthFlow *flow, GError **error)
{
  const gchar *api = MESH_MOJANG_SERVICES "/minecraft/profile/skins";
  if (!flow->skin || g_bytes_get_size (flow->skin) == 0)
    return mesh_auth_step_bearer (flow, "DELETE", MESH_MOJANG_SERVICES "/minecraft/profile/skins/active", NULL);

  g_autoptr (GdkPixbuf) skin = mesh_skin_decode (flow->skin, error);
  if (!skin)
    return NULL;
  g_autoptr (SoupMultipart) form = soup_multipart_new ("multipart/form-data");
  soup_multipart_append_form_file (form, "file", "skin.png", "image/png", flow->skin);
  soup_multipart_append_form_string (form, "variant", flow->slim_skin ? "SLIM" : "CLASSIC");

  SoupMessage *message = mesh_auth_step_bearer (flow, "POST", api, NULL);
  SoupMessageHeaders *headers = soup_message_get_request_headers (message);
  g_autoptr (GBytes) payload = NULL;
  soup_multipart_to_message (form, headers, &payload);
  const gchar *header = soup_message_headers_get_one (headers, "Content-Type");
  g_autofree gchar *type = g_strdup (header);
  soup_message_set_request_body_from_bytes (message, type, payload);
  return message;
}

static MeshAuthStepResult
accept (MeshAuthFlow *flow, const MeshAuthReply *reply, GError **error)
{
  (void) flow;
  return mesh_auth_step_success (reply, error) ? MESH_AUTH_STEP_DONE : MESH_AUTH_STEP_ERROR;
}

const MeshAuthStep mesh_set_skin_step = { "Changing the Minecraft skin", request, accept };
