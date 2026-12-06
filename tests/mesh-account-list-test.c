#include "mesh-account-list.h"
#include "mesh-parsers.h"

#ifdef MESH_MINECRAFT_HTTP
#include "mesh-auth-flow.h"
#include "mesh-entitlements-step.h"
#include "mesh-launcher-login-step.h"
#include "mesh-msa-step.h"
#include "mesh-msa.h"
#include "mesh-set-cape-step.h"
#include "mesh-set-skin-step.h"
#include "mesh-xbox-profile-step.h"
#include "mesh-xbox-user-step.h"
#endif

static JsonObject *
object (const gchar *text)
{
  g_autoptr (GError) error = NULL;
  g_autoptr (GBytes) bytes = g_bytes_new (text, strlen (text));
  g_autoptr (JsonNode) node = mesh_json_parse (bytes, TRUE, &error);
  g_assert_no_error (error);
  return json_object_ref (json_node_get_object (node));
}

static void
account_compatibility (void)
{
  g_autoptr (GError) error = NULL;
  g_autofree gchar *directory = g_dir_make_tmp ("meshmc-accounts-test-XXXXXX", &error);
  g_assert_no_error (error);
  g_autofree gchar *path = g_build_filename (directory, "accounts.json", NULL);
  g_autoptr (JsonObject) original = object (
      "{\"type\":\"MSA\",\"msa\":{\"token\":\"dummy\",\"refresh_token\":\"local-test\"},"
      "\"xrp-main\":{\"extra\":{\"xid\":\"test-xid\",\"gtg\":\"test-gamertag\"}},"
      "\"ygg\":{\"token\":\"offline-token\"},"
      "\"profile\":{\"id\":\"0123456789abcdef0123456789abcdef\",\"name\":\"Player\",\"skin\":{\"variant\":\"SLIM\"},\"capes\":[]}}");
  g_autoptr (MeshMinecraftAccount) account = mesh_minecraft_account_read (original, &error);
  g_assert_no_error (error);
  g_assert_true (mesh_minecraft_account_should_refresh (account));
  g_autoptr (MeshAccountList) list = mesh_account_list_new (path, TRUE);
  g_autoptr (MeshMinecraftAccount) added = mesh_account_list_add (list, account, &error);
  g_assert_no_error (error);
  g_assert_true (added == account);
  g_assert_true (mesh_account_list_set_default (list, account, &error));
  g_assert_no_error (error);
  g_assert_true (mesh_account_list_load (list, &error));
  g_assert_no_error (error);
  g_autoptr (MeshMinecraftAccount) restored = mesh_account_list_find_xid (list, "test-xid");
  g_assert_true (restored == mesh_account_list_default (list));
  g_assert_cmpstr (mesh_minecraft_account_gamertag (restored), ==, "test-gamertag");

  g_autoptr (MeshAuthSession) offline = mesh_minecraft_account_session (restored, FALSE);
  g_assert_cmpint (mesh_auth_session_data (offline)->status, ==, MESH_AUTH_PLAYABLE_OFFLINE);
  g_assert_cmpstr (mesh_auth_session_data (offline)->player_name, ==, "Player");
  g_assert_cmpstr (mesh_auth_session_data (offline)->session, ==, "-");
  g_assert_true (mesh_minecraft_account_from_session (offline) == restored);
  mesh_minecraft_account_set_state (restored, MESH_ACCOUNT_ONLINE);
  g_autoptr (MeshAuthSession) online = mesh_minecraft_account_session (restored, TRUE);
  g_assert_cmpint (mesh_auth_session_data (online)->status, ==, MESH_AUTH_PLAYABLE_ONLINE);
  g_autoptr (GHashTable) censor = mesh_auth_session_censor (online);
  g_assert_true (g_hash_table_contains (censor, "offline-token"));
  mesh_minecraft_account_change_use (restored, TRUE);
  g_assert_false (mesh_minecraft_account_should_refresh (restored));
  mesh_minecraft_account_change_use (restored, FALSE);

  g_assert_true (mesh_account_list_remove (list, restored, &error));
  g_assert_no_error (error);
  g_assert_null (mesh_account_list_default (list));
  g_assert_cmpuint (g_list_model_get_n_items (mesh_account_list_model (list)), ==, 0);
  g_assert_true (mesh_fs_remove (directory, &error));
  g_assert_no_error (error);
}

static void
account_parsers (void)
{
  g_autoptr (GError) error = NULL;
  g_autoptr (JsonObject) account = object ("{\"type\":\"MSA\"}");
  g_autoptr (JsonObject) access = object ("{\"access_token\":\"access\",\"refresh_token\":\"refresh\",\"expires_in\":3600}");
  g_assert_true (mesh_auth_parse_access (account, "msa", access, &error));
  g_assert_no_error (error);
  g_autoptr (JsonObject) renewed = object ("{\"access_token\":\"replacement\",\"expires_in\":3600}");
  g_assert_true (mesh_auth_parse_access (account, "msa", renewed, &error));
  g_assert_no_error (error);
  g_assert_cmpstr (mesh_account_json_string (mesh_account_json_object (account, "msa"), "refresh_token"), ==, "refresh");
  g_autoptr (JsonObject) xbox = object ("{\"Token\":\"xbox\",\"IssueInstant\":\"2026-01-01T00:00:00Z\",\"NotAfter\":\"2026-01-02T00:00:00Z\","
                                        "\"DisplayClaims\":{\"xui\":[{\"uhs\":\"u\",\"xid\":\"42\"}]}}");
  g_assert_true (mesh_auth_parse_xbox (account, "utoken", xbox, &error));
  g_assert_no_error (error);
  g_assert_cmpstr (mesh_account_json_string (mesh_account_data_token_extra (account, "utoken"), "xid"), ==, "42");
  g_autoptr (JsonObject) entitlement = object ("{\"items\":[{\"name\":\"product_minecraft\"},{\"name\":\"game_minecraft\"}]}");
  g_assert_true (mesh_auth_parse_entitlements (account, entitlement, &error));
  g_assert_no_error (error);
  g_assert_true (mesh_account_data_can_play (account));
  g_autoptr (JsonObject) profile = object ("{\"id\":\"id\",\"name\":\"Player\",\"skins\":[{\"state\":\"ACTIVE\","
                                           "\"id\":\"skin\",\"url\":\"https://textures.minecraft.net/texture/test\",\"variant\":\"SLIM\"}],"
                                           "\"capes\":[{\"state\":\"ACTIVE\",\"id\":\"cape\",\"url\":\"https://textures.minecraft.net/texture/cape\",\"alias\":\"Cape\"}]}");
  g_assert_true (mesh_auth_parse_profile (account, profile, &error));
  g_assert_no_error (error);
  JsonObject *stored = mesh_account_json_object (account, "profile");
  g_assert_cmpstr (mesh_account_json_string (stored, "cape"), ==, "cape");
  g_assert_cmpstr (mesh_account_json_string (mesh_account_json_object (stored, "skin"), "variant"), ==, "SLIM");
}

#ifdef MESH_MINECRAFT_HTTP
static MeshAuthReply
reply (guint status, const gchar *body)
{
  return (MeshAuthReply){ .status = status, .body = g_bytes_new_static (body, strlen (body)) };
}

static void
device_flow_messages (void)
{
  g_autoptr (GError) error = NULL;
  MeshAuthFlow flow = { .record = json_object_new (), .client_id = "local-test-client", .interactive = TRUE };
  g_autoptr (SoupMessage) code_message = mesh_msa_device_code_step.request (&flow, &error);
  g_assert_no_error (error);
  g_assert_cmpstr (soup_message_get_method (code_message), ==, "POST");

  MeshAuthReply rejected = reply (200, "{\"error\":\"invalid_request\",\"error_codes\":[16000]}");
  g_assert_cmpint (mesh_msa_device_code_step.accept (&flow, &rejected, &error), ==, MESH_AUTH_STEP_ERROR);
  g_bytes_unref (rejected.body);
  g_assert_error (error, G_IO_ERROR, G_IO_ERROR_PERMISSION_DENIED);
  g_assert_nonnull (strstr (error->message, "AADSTS16000"));
  g_clear_error (&error);

  MeshAuthReply code = reply (200, "{\"device_code\":\"device\",\"user_code\":\"code\",\"verification_uri\":\"https://example.invalid/\",\"expires_in\":900,\"interval\":5}");
  g_assert_cmpint (mesh_msa_device_code_step.accept (&flow, &code, &error), ==, MESH_AUTH_STEP_DONE);
  g_bytes_unref (code.body);
  g_assert_no_error (error);
  g_assert_cmpstr (flow.user_code, ==, "code");
  g_autoptr (SoupMessage) token_request = mesh_msa_token_step.request (&flow, &error);
  g_assert_no_error (error);
  g_assert_nonnull (token_request);

  MeshAuthReply pending = reply (400, "{\"error\":\"authorization_pending\"}");
  g_assert_cmpint (mesh_msa_token_step.accept (&flow, &pending, &error), ==, MESH_AUTH_STEP_WAIT);
  g_bytes_unref (pending.body);
  g_assert_no_error (error);
  g_assert_cmpuint (flow.poll_interval, ==, 5);
  MeshAuthReply throttled = reply (400, "{\"error\":\"slow_down\"}");
  g_assert_cmpint (mesh_msa_token_step.accept (&flow, &throttled, &error), ==, MESH_AUTH_STEP_WAIT);
  g_bytes_unref (throttled.body);
  g_assert_no_error (error);
  g_assert_cmpuint (flow.poll_interval, ==, 10);

  MeshAuthReply accepted = reply (200, "{\"access_token\":\"access\",\"refresh_token\":\"refresh\",\"expires_in\":3600}");
  g_assert_cmpint (mesh_msa_token_step.accept (&flow, &accepted, &error), ==, MESH_AUTH_STEP_DONE);
  g_bytes_unref (accepted.body);
  g_assert_no_error (error);
  g_autoptr (SoupMessage) xbox = mesh_xbox_user_step.request (&flow, &error);
  g_assert_no_error (error);
  g_assert_cmpstr (g_uri_get_host (soup_message_get_uri (xbox)), ==, "user.auth.xboxlive.com");
  mesh_auth_flow_clear (&flow);
}
typedef struct
{
  GMainLoop *loop;
  MeshAuthReply *reply;
  GError *error;
} HttpResult;

static void
http_completed (GObject *source, GAsyncResult *result, gpointer data)
{
  HttpResult *http = data;
  http->reply = mesh_auth_request_finish (SOUP_SESSION (source), result, &http->error);
  g_main_loop_quit (http->loop);
}

static void
fake_auth (SoupServer *server, SoupServerMessage *message, const gchar *path, GHashTable *params, gpointer data)
{
  (void) server;
  (void) params;
  (void) data;
  if (g_str_equal (path, "/devicecode"))
    {
      SoupMessageBody *body = soup_server_message_get_request_body (message);
      g_autofree gchar *form = g_strndup (body->data, body->length);
      g_autoptr (GHashTable) fields = soup_form_decode (form);
      g_assert_cmpuint (g_hash_table_size (fields), ==, 2);
      g_assert_cmpstr (g_hash_table_lookup (fields, "client_id"), ==, "local-test-client");
      g_assert_cmpstr (g_hash_table_lookup (fields, "scope"), ==, "XboxLive.signin offline_access");
      static const gchar payload[] =
          "{\"device_code\":\"device\",\"user_code\":\"code\",\"verification_url\":\"https://www.microsoft.com/link\",\"expires_in\":900}";
      soup_server_message_set_status (message, SOUP_STATUS_OK, NULL);
      soup_server_message_set_response (message, "application/json", SOUP_MEMORY_STATIC, payload, sizeof payload - 1);
      return;
    }
  if (g_str_equal (path, "/large"))
    {
      const gsize size = 5 * 1024 * 1024;
      gchar *body = g_malloc0 (size);
      soup_server_message_set_status (message, SOUP_STATUS_OK, NULL);
      soup_server_message_set_response (message, "application/octet-stream", SOUP_MEMORY_TAKE, body, size);
      return;
    }
  soup_server_message_set_status (message, SOUP_STATUS_BAD_REQUEST, NULL);
  static const gchar payload[] = "{\"error\":\"authorization_pending\"}";
  soup_server_message_set_response (message, "application/json", SOUP_MEMORY_STATIC, payload, sizeof payload - 1);
}

static void
device_flow_validation (void)
{
  const gchar *const invalid_urls[] = {
    "http://example.invalid/link",
    "https://example.invalid@example.invalid/link",
    "/link",
  };
  MeshAuthFlow flow = { .record = json_object_new (), .interactive = TRUE };
  g_autoptr (GError) error = NULL;
  for (guint i = 0; i < G_N_ELEMENTS (invalid_urls); ++i)
    {
      g_autofree gchar *body = g_strdup_printf (
          "{\"device_code\":\"device\",\"user_code\":\"code\",\"verification_uri\":\"%s\",\"expires_in\":900}", invalid_urls[i]);
      MeshAuthReply invalid = reply (SOUP_STATUS_OK, body);
      g_assert_cmpint (mesh_msa_device_code_step.accept (&flow, &invalid, &error), ==, MESH_AUTH_STEP_ERROR);
      g_bytes_unref (invalid.body);
      g_assert_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA);
      g_assert_null (flow.device_code);
      g_assert_null (flow.user_code);
      g_assert_null (flow.verification_uri);
      g_clear_error (&error);
    }

  MeshAuthReply code = reply (SOUP_STATUS_OK,
                              "{\"device_code\":\"device\",\"user_code\":\"code\",\"verification_url\":\"https://example.invalid/link\",\"expires_in\":900}");
  g_assert_cmpint (mesh_msa_device_code_step.accept (&flow, &code, &error), ==, MESH_AUTH_STEP_DONE);
  g_bytes_unref (code.body);
  g_assert_no_error (error);
  g_assert_cmpstr (flow.verification_uri, ==, "https://example.invalid/link");
  g_assert_cmpuint (flow.poll_interval, ==, 5);
  MeshAuthReply rate_limited = reply (429, "Try again later");
  g_assert_cmpint (mesh_msa_token_step.accept (&flow, &rate_limited, &error), ==, MESH_AUTH_STEP_WAIT);
  g_bytes_unref (rate_limited.body);
  g_assert_no_error (error);
  g_assert_cmpuint (flow.poll_interval, ==, 10);
  MeshAuthReply expired = reply (SOUP_STATUS_BAD_REQUEST, "{\"error\":\"expired_token\"}");
  g_assert_cmpint (mesh_msa_token_step.accept (&flow, &expired, &error), ==, MESH_AUTH_STEP_ERROR);
  g_bytes_unref (expired.body);
  g_assert_error (error, G_IO_ERROR, G_IO_ERROR_TIMED_OUT);
  mesh_auth_flow_clear (&flow);
}

static void
method_not_allowed (void)
{
  g_autoptr (GError) error = NULL;
  MeshAuthFlow flow = { .record = object ("{}") };
  MeshAuthReply rejected = reply (SOUP_STATUS_METHOD_NOT_ALLOWED, "{}");
  g_autoptr (SoupMessage) initial_login = mesh_launcher_login_step.request (&flow, &error);
  g_assert_cmpstr (g_uri_get_path (soup_message_get_uri (initial_login)), ==, "/launcher/login");
  g_assert_cmpint (mesh_launcher_login_step.accept (&flow, &rejected, &error), ==, MESH_AUTH_STEP_RETRY);
  g_assert_no_error (error);
  g_autoptr (SoupMessage) alternate_login = mesh_launcher_login_step.request (&flow, &error);
  g_assert_cmpstr (soup_message_get_method (alternate_login), ==, "POST");
  g_assert_cmpstr (g_uri_get_path (soup_message_get_uri (alternate_login)), ==, "/authentication/login_with_xbox");
  g_assert_cmpint (mesh_launcher_login_step.accept (&flow, &rejected, &error), ==, MESH_AUTH_STEP_ERROR);
  g_assert_error (error, G_IO_ERROR, G_IO_ERROR_FAILED);
  g_clear_error (&error);

  g_autoptr (SoupMessage) initial_license = mesh_entitlements_step.request (&flow, &error);
  g_assert_cmpstr (g_uri_get_path (soup_message_get_uri (initial_license)), ==, "/entitlements/license");
  g_assert_cmpint (mesh_entitlements_step.accept (&flow, &rejected, &error), ==, MESH_AUTH_STEP_RETRY);
  g_assert_no_error (error);
  g_autoptr (SoupMessage) alternate_license = mesh_entitlements_step.request (&flow, &error);
  g_assert_cmpstr (soup_message_get_method (alternate_license), ==, "GET");
  g_assert_cmpstr (g_uri_get_path (soup_message_get_uri (alternate_license)), ==, "/entitlements/mcstore");
  MeshAuthReply empty_store = reply (SOUP_STATUS_OK, "{\"items\":[]}");
  g_assert_cmpint (mesh_entitlements_step.accept (&flow, &empty_store, &error), ==, MESH_AUTH_STEP_DONE);
  g_bytes_unref (empty_store.body);
  g_assert_false (mesh_account_data_can_play (flow.record));
  g_assert_cmpint (mesh_xbox_profile_step.accept (&flow, &rejected, &error), ==, MESH_AUTH_STEP_DONE);
  g_assert_no_error (error);
  g_bytes_unref (rejected.body);
  mesh_auth_flow_clear (&flow);
}

static void
appearance_requests (void)
{
  g_autoptr (JsonObject) saved = object ("{\"profile\":{\"cape\":\"old-cape\"}}");
  const MeshAccountOptions change_cape = { .operation = MESH_ACCOUNT_CHANGE_APPEARANCE, .cape_id = "new-cape" };
  g_autoptr (GPtrArray) cape_steps = mesh_msa_steps (&change_cape, saved);
  g_assert_true (g_ptr_array_find (cape_steps, &mesh_set_cape_step, NULL));
  g_assert_false (g_ptr_array_find (cape_steps, &mesh_set_skin_step, NULL));

  g_autoptr (GBytes) reset = g_bytes_new_static ("", 0);
  const MeshAccountOptions reset_skin = { .operation = MESH_ACCOUNT_CHANGE_APPEARANCE, .skin = reset };
  g_autoptr (GPtrArray) reset_steps = mesh_msa_steps (&reset_skin, saved);
  g_assert_true (g_ptr_array_find (reset_steps, &mesh_set_skin_step, NULL));
  g_assert_false (g_ptr_array_find (reset_steps, &mesh_set_cape_step, NULL));
  MeshAuthFlow flow = { .record = json_object_ref (saved), .skin = reset };
  g_autoptr (GError) error = NULL;
  g_autoptr (SoupMessage) message = mesh_set_skin_step.request (&flow, &error);
  g_assert_no_error (error);
  g_assert_cmpstr (soup_message_get_method (message), ==, "DELETE");
  g_assert_cmpstr (g_uri_get_path (soup_message_get_uri (message)), ==, "/minecraft/profile/skins/active");
  mesh_auth_flow_clear (&flow);
}

static void
auth_transport (void)
{
  g_autoptr (SoupServer) server = soup_server_new (NULL, NULL);
  g_autoptr (GError) error = NULL;
  if (!soup_server_listen_local (server, 0, SOUP_SERVER_LISTEN_IPV4_ONLY, &error))
    {
      g_test_skip (error->message);
      return;
    }
  soup_server_add_handler (server, NULL, fake_auth, NULL, NULL);
  GSList *uris = soup_server_get_uris (server);
  g_autofree gchar *base = g_uri_to_string (uris->data);
  g_slist_free_full (uris, (GDestroyNotify) g_uri_unref);
  g_autoptr (SoupSession) session = soup_session_new ();
  g_autoptr (GMainLoop) loop = g_main_loop_new (NULL, FALSE);
  g_autoptr (SoupMessage) message = soup_message_new ("POST", base);
  HttpResult result = { .loop = loop };
  mesh_auth_request_async (session, message, NULL, http_completed, &result);
  g_main_loop_run (loop);
  g_assert_no_error (result.error);
  g_assert_nonnull (result.reply);
  g_assert_cmpuint (result.reply->status, ==, SOUP_STATUS_BAD_REQUEST);
  g_clear_pointer (&result.reply, mesh_auth_reply_free);

  g_autofree gchar *large = g_strconcat (base, "large", NULL);
  g_autoptr (SoupMessage) big = soup_message_new ("GET", large);
  mesh_auth_request_async (session, big, NULL, http_completed, &result);
  g_main_loop_run (loop);
  g_assert_null (result.reply);
  g_assert_error (result.error, G_IO_ERROR, G_IO_ERROR_NO_SPACE);
  g_clear_error (&result.error);
  MeshAuthFlow flow = { .client_id = "local-test-client", .interactive = TRUE };
  g_autofree gchar *local = g_strconcat (base, "devicecode", NULL);
  g_autoptr (GUri) uri = g_uri_parse (local, G_URI_FLAGS_NONE, &error);
  g_assert_no_error (error);
  g_autoptr (SoupMessage) device = mesh_msa_device_code_step.request (&flow, &error);
  g_assert_no_error (error);
  soup_message_set_uri (device, uri);
  mesh_auth_request_async (session, device, NULL, http_completed, &result);
  g_main_loop_run (loop);
  g_assert_no_error (result.error);
  g_assert_nonnull (result.reply);
  g_assert_cmpint (mesh_msa_device_code_step.accept (&flow, result.reply, &error), ==, MESH_AUTH_STEP_DONE);
  g_assert_no_error (error);
  g_assert_cmpstr (flow.verification_uri, ==, "https://www.microsoft.com/link");
  g_clear_pointer (&result.reply, mesh_auth_reply_free);
  mesh_auth_flow_clear (&flow);
  soup_server_disconnect (server);
}

#endif

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add_func ("/minecraft-auth/accounts-json", account_compatibility);
  g_test_add_func ("/minecraft-auth/response-parsers", account_parsers);
#ifdef MESH_MINECRAFT_HTTP
  g_test_add_func ("/minecraft-auth/device-flow-messages", device_flow_messages);
  g_test_add_func ("/minecraft-auth/device-flow-validation", device_flow_validation);
  g_test_add_func ("/minecraft-auth/method-not-allowed", method_not_allowed);
  g_test_add_func ("/minecraft-auth/appearance-requests", appearance_requests);
  g_test_add_func ("/minecraft-auth/http-transport", auth_transport);
#endif
  return g_test_run ();
}
