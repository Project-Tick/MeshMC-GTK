#include "GetSkinStep.h"

#include "minecraft/auth/flows/AuthFlow.h"
#include "skins/SkinUtils.h"

static JsonObject *
profile_skin (MeshAuthFlow *flow)
{
  return mesh_account_json_object (mesh_account_json_object (flow->record, "profile"), "skin");
}

static SoupMessage *
request (MeshAuthFlow *flow, GError **error)
{
  (void) error;
  const gchar *url = mesh_account_json_string (profile_skin (flow), "url");
  g_autoptr (GUri) uri = *url ? g_uri_parse (url, G_URI_FLAGS_NONE, NULL) : NULL;
  if (!uri || g_strcmp0 (g_uri_get_host (uri), "textures.minecraft.net") != 0)
    return NULL;
  if (g_strcmp0 (g_uri_get_scheme (uri), "https") == 0)
    return soup_message_new ("GET", url);
  if (g_str_has_prefix (url, "http://"))
    {
      g_autofree gchar *secured = g_strconcat ("https://", url + strlen ("http://"), NULL);
      return soup_message_new ("GET", secured);
    }
  return NULL;
}

static MeshAuthStepResult
accept (MeshAuthFlow *flow, const MeshAuthReply *reply, GError **error)
{
  (void) error;
  g_autoptr (GdkPixbuf) pixels = SOUP_STATUS_IS_SUCCESSFUL (reply->status) ? mesh_skin_decode (reply->body, NULL) : NULL;
  if (pixels)
    {
      gsize size;
      const guchar *bytes = g_bytes_get_data (reply->body, &size);
      g_autofree gchar *encoded = g_base64_encode (bytes, size);
      json_object_set_string_member (profile_skin (flow), "data", encoded);
    }
  return MESH_AUTH_STEP_DONE;
}

const MeshAuthStep mesh_get_skin_step = { "Fetching the Minecraft skin", request, accept };
