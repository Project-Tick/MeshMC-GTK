#include "mesh-account-data.h"
#include "mesh-json.h"
#include "mesh-minecraft-account.h"
#include "mesh-task.h"

#ifdef MESH_MINECRAFT_HTTP
#include "mesh-account-task.h"
#include "mesh-auth-request.h"

#include <gdk/gdk.h>

typedef struct
{
  SoupServer *server;
  SoupSession *session;
  GUri *base;
  const gchar *device_response;
  const gchar *token_error;
  gboolean token_pending;
  const gchar *xsts_error;
  guint xbox_user_status;
  guint token_attempts;
  gchar *device_form;
  gchar *token_form;
} AuthFixture;

static void
route_local (SoupSession *session, SoupMessage *message, gpointer data)
{
  (void) session;
  GUri *original = soup_message_get_uri (message);
  g_autoptr (GUri) local = g_uri_build (G_URI_FLAGS_ENCODED, g_uri_get_scheme (data), NULL, g_uri_get_host (data),
                                        g_uri_get_port (data), g_uri_get_path (original), g_uri_get_query (original), NULL);
  soup_message_set_uri (message, local);
}

static void
respond_json (SoupServerMessage *message, guint status, const gchar *body)
{
  soup_server_message_set_status (message, status, NULL);
  soup_server_message_set_response (message, "application/json", SOUP_MEMORY_STATIC, body, strlen (body));
}

static GBytes *
test_skin (void)
{
  static GBytes *skin;
  if (!skin)
    {
      static const guint8 pixels[64 * 64 * 4] = { 0 };
      g_autoptr (GBytes) bytes = g_bytes_new_static (pixels, sizeof pixels);
      g_autoptr (GdkTexture) texture = gdk_memory_texture_new (64, 64, GDK_MEMORY_R8G8B8A8, bytes, 64 * 4);
      skin = gdk_texture_save_to_png_bytes (texture);
      g_assert_nonnull (skin);
    }
  return skin;
}

static void
capture_form (SoupServerMessage *message, gchar **captured)
{
  SoupMessageBody *body = soup_server_message_get_request_body (message);
  g_free (*captured);
  *captured = g_strndup (body->data, body->length);
}

static void
auth_server (SoupServer *server, SoupServerMessage *message, const gchar *path, GHashTable *query, gpointer data)
{
  (void) server;
  (void) query;
  AuthFixture *fixture = data;
  if (g_str_equal (path, "/consumers/oauth2/v2.0/devicecode"))
    {
      capture_form (message, &fixture->device_form);
      static const gchar code[] = "{\"device_code\":\"device\",\"user_code\":\"ABCD-EFGH\","
                                  "\"verification_uri\":\"https://www.microsoft.com/link\",\"expires_in\":900,\"interval\":1}";
      respond_json (message, SOUP_STATUS_OK, fixture->device_response ? fixture->device_response : code);
      return;
    }
  if (g_str_equal (path, "/consumers/oauth2/v2.0/token"))
    {
      ++fixture->token_attempts;
      capture_form (message, &fixture->token_form);
      if (fixture->token_error)
        {
          respond_json (message, SOUP_STATUS_BAD_REQUEST, fixture->token_error);
          return;
        }
      if (fixture->token_pending && fixture->token_attempts == 1)
        {
          respond_json (message, SOUP_STATUS_BAD_REQUEST, "{\"error\":\"authorization_pending\"}");
          return;
        }
      static const gchar access[] = "{\"access_token\":\"access\",\"refresh_token\":\"refresh\",\"expires_in\":3600}";
      respond_json (message, SOUP_STATUS_OK, access);
      return;
    }
  if (g_str_equal (path, "/user/authenticate"))
    {
      if (fixture->xbox_user_status)
        {
          soup_server_message_set_status (message, fixture->xbox_user_status, NULL);
          return;
        }
      static const gchar user[] = "{\"Token\":\"u-token\",\"IssueInstant\":\"2026-01-01T00:00:00Z\","
                                  "\"NotAfter\":\"2027-01-01T00:00:00Z\",\"DisplayClaims\":"
                                  "{\"xui\":[{\"uhs\":\"uhs\",\"xid\":\"42\",\"gtg\":\"TestTag\"}]}}";
      respond_json (message, SOUP_STATUS_OK, user);
      return;
    }
  if (g_str_equal (path, "/xsts/authorize"))
    {
      if (fixture->xsts_error)
        {
          respond_json (message, SOUP_STATUS_UNAUTHORIZED, fixture->xsts_error);
          return;
        }
      /* Both authorizations share the endpoint; the relying party tells them apart. */
      SoupMessageBody *body = soup_server_message_get_request_body (message);
      g_autoptr (GBytes) raw = g_bytes_new (body->data, body->length);
      g_autoptr (JsonNode) node = mesh_json_parse (raw, TRUE, NULL);
      const gchar *party = node ? json_object_get_string_member (json_node_get_object (node), "RelyingParty") : NULL;
      g_assert_nonnull (party);
      g_assert_true (g_str_equal (party, "http://xboxlive.com") || g_str_equal (party, "rp://api.minecraftservices.com/"));
      static const gchar token[] = "{\"Token\":\"xsts\",\"IssueInstant\":\"2026-01-01T00:00:00Z\","
                                   "\"NotAfter\":\"2027-01-01T00:00:00Z\",\"DisplayClaims\":"
                                   "{\"xui\":[{\"uhs\":\"uhs\",\"xid\":\"42\",\"gtg\":\"TestTag\"}]}}";
      respond_json (message, SOUP_STATUS_OK, token);
      return;
    }
  if (g_str_equal (path, "/launcher/login"))
    {
      soup_server_message_set_status (message, SOUP_STATUS_METHOD_NOT_ALLOWED, NULL);
      return;
    }
  if (g_str_equal (path, "/authentication/login_with_xbox"))
    {
      respond_json (message, SOUP_STATUS_OK, "{\"access_token\":\"ygg-token\",\"expires_in\":3600}");
      return;
    }
  if (g_str_equal (path, "/users/me/profile/settings"))
    {
      /* The launcher keeps the Xbox identity from the XSTS response. */
      soup_server_message_set_status (message, SOUP_STATUS_METHOD_NOT_ALLOWED, NULL);
      return;
    }
  if (g_str_equal (path, "/entitlements/license"))
    {
      soup_server_message_set_status (message, SOUP_STATUS_METHOD_NOT_ALLOWED, NULL);
      return;
    }
  if (g_str_equal (path, "/entitlements/mcstore"))
    {
      respond_json (message, SOUP_STATUS_OK, "{\"items\":[{\"name\":\"product_minecraft\"},{\"name\":\"game_minecraft\"}]}");
      return;
    }
  if (g_str_equal (path, "/minecraft/profile"))
    {
      static const gchar profile[] = "{\"id\":\"0123456789abcdef0123456789abcdef\",\"name\":\"Player\","
                                     "\"skins\":[{\"state\":\"ACTIVE\",\"id\":\"skin-id\","
                                     "\"url\":\"https://textures.minecraft.net/texture/test\",\"variant\":\"SLIM\"}],"
                                     "\"capes\":[]}";
      respond_json (message, SOUP_STATUS_OK, profile);
      return;
    }
  if (g_str_equal (path, "/texture/test"))
    {
      GBytes *skin = test_skin ();
      soup_server_message_set_status (message, SOUP_STATUS_OK, NULL);
      soup_server_message_set_response (message, "image/png", SOUP_MEMORY_COPY,
                                        g_bytes_get_data (skin, NULL), g_bytes_get_size (skin));
      return;
    }
  soup_server_message_set_status (message, SOUP_STATUS_NOT_FOUND, NULL);
}

static gboolean
auth_begin (AuthFixture *fixture)
{
  g_autoptr (GError) error = NULL;
  fixture->server = soup_server_new (NULL, NULL);
  if (!soup_server_listen_local (fixture->server, 0, SOUP_SERVER_LISTEN_IPV4_ONLY, &error))
    {
      g_test_skip (error->message);
      g_object_unref (fixture->server);
      fixture->server = NULL;
      return FALSE;
    }
  soup_server_add_handler (fixture->server, NULL, auth_server, fixture, NULL);
  GSList *uris = soup_server_get_uris (fixture->server);
  fixture->base = g_uri_ref (uris->data);
  g_slist_free_full (uris, (GDestroyNotify) g_uri_unref);
  fixture->session = soup_session_new ();
  g_signal_connect (fixture->session, "request-queued", G_CALLBACK (route_local), fixture->base);
  return TRUE;
}

static void
auth_end (AuthFixture *fixture)
{
  soup_server_disconnect (fixture->server);
  g_object_unref (fixture->server);
  g_object_unref (fixture->session);
  g_uri_unref (fixture->base);
  g_free (fixture->device_form);
  g_free (fixture->token_form);
}

typedef struct
{
  GMainLoop *loop;
  gboolean abort_in_code;
  gboolean code;
  gchar *code_uri;
  gchar *code_text;
  guint expires;
  gboolean cleared;
} TaskState;

static void
clear_task_state (TaskState *state)
{
  g_free (state->code_uri);
  g_free (state->code_text);
}

G_DEFINE_AUTO_CLEANUP_CLEAR_FUNC (TaskState, clear_task_state)

static void
on_code (MeshAccountTask *task, const gchar *uri, const gchar *code, guint expires, gpointer data)
{
  TaskState *state = data;
  state->code = TRUE;
  g_free (state->code_uri);
  state->code_uri = g_strdup (uri);
  g_free (state->code_text);
  state->code_text = g_strdup (code);
  state->expires = expires;
  if (state->abort_in_code)
    g_assert_true (mesh_task_abort (MESH_TASK (task)));
}

static void
on_cleared (MeshAccountTask *task, gpointer data)
{
  (void) task;
  ((TaskState *) data)->cleared = TRUE;
}

static void
on_finished (MeshTask *task, gpointer data)
{
  (void) task;
  g_main_loop_quit (data);
}

static void
run_task (MeshTask *task, TaskState *state)
{
  g_autoptr (GMainLoop) loop = g_main_loop_new (NULL, FALSE);
  g_signal_connect (task, "verification-code", G_CALLBACK (on_code), state);
  g_signal_connect (task, "verification-cleared", G_CALLBACK (on_cleared), state);
  g_signal_connect (task, "finished", G_CALLBACK (on_finished), loop);
  g_assert_true (mesh_task_start (task));
  /* Tasks rejected in execute() finish before the loop starts. */
  if (mesh_task_state (task) == MESH_TASK_RUNNING)
    g_main_loop_run (loop);
  g_signal_handlers_disconnect_by_data (task, loop);
}

static void
login_flow (void)
{
  AuthFixture fixture = { .token_pending = TRUE };
  if (!auth_begin (&fixture))
    return;
  const MeshAccountOptions options = { .operation = MESH_ACCOUNT_LOGIN, .client_id = "local-test-client" };
  g_autoptr (MeshMinecraftAccount) account = mesh_minecraft_account_new ();
  const MeshAccountState before = mesh_minecraft_account_state (account);
  g_autoptr (MeshTask) task = mesh_account_task_new (account, fixture.session, &options);
  g_auto (TaskState) state = { 0 };
  run_task (task, &state);

  g_assert_cmpint (mesh_task_state (task), ==, MESH_TASK_SUCCEEDED);
  g_assert_null (mesh_task_error (task));
  g_assert_cmpint (mesh_minecraft_account_state (account), ==, MESH_ACCOUNT_ONLINE);
  g_assert_true (state.code);
  g_assert_cmpstr (state.code_uri, ==, "https://www.microsoft.com/link");
  g_assert_cmpstr (state.code_text, ==, "ABCD-EFGH");
  g_assert_cmpuint (state.expires, ==, 900);
  g_assert_true (state.cleared);
  g_assert_cmpuint (fixture.token_attempts, ==, 2);

  g_autoptr (GHashTable) device = soup_form_decode (fixture.device_form);
  g_assert_cmpstr (g_hash_table_lookup (device, "client_id"), ==, "local-test-client");
  g_assert_cmpstr (g_hash_table_lookup (device, "scope"), ==, "XboxLive.signin offline_access");
  g_autoptr (GHashTable) token = soup_form_decode (fixture.token_form);
  g_assert_cmpstr (g_hash_table_lookup (token, "grant_type"), ==, "urn:ietf:params:oauth:grant-type:device_code");
  g_assert_cmpstr (g_hash_table_lookup (token, "device_code"), ==, "device");

  g_assert_cmpstr (mesh_minecraft_account_profile_name (account), ==, "Player");
  g_assert_cmpstr (mesh_minecraft_account_gamertag (account), ==, "TestTag");
  g_assert_cmpstr (mesh_minecraft_account_xid (account), ==, "42");
  g_autoptr (GBytes) skin = mesh_minecraft_account_skin (account);
  g_assert_nonnull (skin);
  g_assert_cmpuint (g_bytes_get_size (skin), ==, g_bytes_get_size (test_skin ()));
  g_assert_cmpmem (g_bytes_get_data (skin, NULL), g_bytes_get_size (skin),
                   g_bytes_get_data (test_skin (), NULL), g_bytes_get_size (test_skin ()));
  g_autoptr (JsonObject) stored = mesh_minecraft_account_write (account);
  g_assert_true (mesh_account_data_can_play (stored));
  g_assert_cmpstr (mesh_account_json_string (mesh_account_json_object (stored, "msa"), "refresh_token"), ==, "refresh");
  g_assert_cmpint (before, !=, MESH_ACCOUNT_ONLINE);
  auth_end (&fixture);
}

static void
login_rejections (void)
{
  const struct
  {
    const gchar *device_response;
    const gchar *xsts_error;
    const gchar *detail;
    MeshAccountState state;
  } cases[] = {
    { "{\"error\":\"invalid_request\",\"error_codes\":[16000]}", NULL, "AADSTS16000", MESH_ACCOUNT_EXPIRED },
    { NULL, "{\"XErr\":2148916233}", "no Xbox profile", MESH_ACCOUNT_ERRORED },
  };
  for (guint i = 0; i < G_N_ELEMENTS (cases); ++i)
    {
      AuthFixture fixture = {
        .token_pending = TRUE,
        .device_response = cases[i].device_response,
        .xsts_error = cases[i].xsts_error,
      };
      if (!auth_begin (&fixture))
        return;
      const MeshAccountOptions options = { .operation = MESH_ACCOUNT_LOGIN, .client_id = "local-test-client" };
      g_autoptr (MeshMinecraftAccount) account = mesh_minecraft_account_new ();
      g_autoptr (MeshTask) task = mesh_account_task_new (account, fixture.session, &options);
      g_auto (TaskState) state = { 0 };
      run_task (task, &state);
      g_assert_cmpint (mesh_task_state (task), ==, MESH_TASK_FAILED);
      const GError *error = mesh_task_error (task);
      g_assert_error (error, G_IO_ERROR, G_IO_ERROR_PERMISSION_DENIED);
      g_assert_nonnull (strstr (error->message, cases[i].detail));
      g_assert_cmpint (mesh_minecraft_account_state (account), ==, cases[i].state);
      auth_end (&fixture);
    }
}

static JsonObject *
saved_account (void)
{
  static const gchar record[] = "{\"type\":\"MSA\",\"msa\":{\"token\":\"old-access\",\"refresh_token\":\"old-refresh\"},"
                                "\"profile\":{\"id\":\"0123456789abcdef0123456789abcdef\",\"name\":\"Player\","
                                "\"skin\":{\"variant\":\"CLASSIC\"},\"capes\":[]}}";
  g_autoptr (GError) error = NULL;
  g_autoptr (GBytes) bytes = g_bytes_new_static (record, sizeof record - 1);
  g_autoptr (JsonNode) node = mesh_json_parse (bytes, TRUE, &error);
  g_assert_no_error (error);
  return json_object_ref (json_node_get_object (node));
}

static void
refresh_flow (void)
{
  AuthFixture fixture = { 0 };
  if (!auth_begin (&fixture))
    return;
  const MeshAccountOptions options = { .operation = MESH_ACCOUNT_REFRESH, .client_id = "local-test-client" };
  g_autoptr (JsonObject) record = saved_account ();
  g_autoptr (MeshMinecraftAccount) account = mesh_minecraft_account_read (record, NULL);
  g_assert_nonnull (account);
  g_autoptr (MeshTask) task = mesh_account_task_new (account, fixture.session, &options);
  g_auto (TaskState) state = { 0 };
  run_task (task, &state);

  g_assert_cmpint (mesh_task_state (task), ==, MESH_TASK_SUCCEEDED);
  g_assert_null (mesh_task_error (task));
  g_assert_cmpint (mesh_minecraft_account_state (account), ==, MESH_ACCOUNT_ONLINE);
  g_assert_false (state.code);
  g_assert_cmpuint (fixture.token_attempts, ==, 1);
  g_autoptr (GHashTable) token = soup_form_decode (fixture.token_form);
  g_assert_cmpstr (g_hash_table_lookup (token, "grant_type"), ==, "refresh_token");
  g_assert_cmpstr (g_hash_table_lookup (token, "refresh_token"), ==, "old-refresh");
  g_assert_cmpstr (mesh_minecraft_account_profile_name (account), ==, "Player");
  g_autoptr (JsonObject) stored = mesh_minecraft_account_write (account);
  g_assert_cmpstr (mesh_account_json_string (mesh_account_json_object (stored, "msa"), "refresh_token"), ==, "refresh");
  auth_end (&fixture);
}

static void
refresh_preserves_microsoft_token (void)
{
  AuthFixture fixture = { .xbox_user_status = SOUP_STATUS_UNAUTHORIZED };
  if (!auth_begin (&fixture))
    return;
  const MeshAccountOptions options = { .operation = MESH_ACCOUNT_REFRESH, .client_id = "local-test-client" };
  g_autoptr (JsonObject) record = saved_account ();
  g_autoptr (MeshMinecraftAccount) account = mesh_minecraft_account_read (record, NULL);
  g_assert_nonnull (account);
  g_autoptr (MeshTask) task = mesh_account_task_new (account, fixture.session, &options);
  g_auto (TaskState) state = { 0 };
  run_task (task, &state);

  g_assert_cmpint (mesh_task_state (task), ==, MESH_TASK_FAILED);
  const GError *error = mesh_task_error (task);
  g_assert_error (error, G_IO_ERROR, G_IO_ERROR_PERMISSION_DENIED);
  g_assert_cmpint (mesh_minecraft_account_state (account), ==, MESH_ACCOUNT_ERRORED);
  /* The tokens refreshed before the failure are kept for the next attempt. */
  g_autoptr (JsonObject) stored = mesh_minecraft_account_write (account);
  g_assert_cmpstr (mesh_account_json_string (mesh_account_json_object (stored, "msa"), "refresh_token"), ==, "refresh");
  g_assert_cmpstr (mesh_minecraft_account_profile_name (account), ==, "Player");
  auth_end (&fixture);
}

static void
abort_during_verification (void)
{
  AuthFixture fixture = { .token_pending = TRUE };
  if (!auth_begin (&fixture))
    return;
  const MeshAccountOptions options = { .operation = MESH_ACCOUNT_LOGIN, .client_id = "local-test-client" };
  g_autoptr (MeshMinecraftAccount) account = mesh_minecraft_account_new ();
  const MeshAccountState before = mesh_minecraft_account_state (account);
  g_autoptr (MeshTask) task = mesh_account_task_new (account, fixture.session, &options);
  g_auto (TaskState) state = { .abort_in_code = TRUE };
  run_task (task, &state);

  g_assert_cmpint (mesh_task_state (task), ==, MESH_TASK_ABORTED);
  g_assert_true (state.code);
  g_assert_true (state.cleared);
  g_assert_cmpint (mesh_minecraft_account_state (account), ==, before);
  auth_end (&fixture);
}

static void
task_rejections (void)
{
  g_autoptr (SoupSession) session = soup_session_new ();
  g_autoptr (MeshMinecraftAccount) account = mesh_minecraft_account_new ();
  const MeshAccountState before = mesh_minecraft_account_state (account);

  mesh_minecraft_account_change_use (account, TRUE);
  const MeshAccountOptions busy = { .operation = MESH_ACCOUNT_LOGIN, .client_id = "local-test-client" };
  g_autoptr (MeshTask) in_use = mesh_account_task_new (account, session, &busy);
  g_auto (TaskState) ignored = { 0 };
  run_task (in_use, &ignored);
  g_assert_cmpint (mesh_task_state (in_use), ==, MESH_TASK_FAILED);
  const GError *error = mesh_task_error (in_use);
  g_assert_error (error, G_IO_ERROR, G_IO_ERROR_FAILED);
  g_assert_nonnull (strstr (error->message, "already in use"));
  g_assert_cmpint (mesh_minecraft_account_state (account), ==, before);

  mesh_minecraft_account_change_use (account, FALSE);
  const MeshAccountOptions unconfigured = { .operation = MESH_ACCOUNT_LOGIN, .client_id = "" };
  g_autoptr (MeshTask) no_client = mesh_account_task_new (account, session, &unconfigured);
  run_task (no_client, &ignored);
  g_assert_cmpint (mesh_task_state (no_client), ==, MESH_TASK_FAILED);
  error = mesh_task_error (no_client);
  g_assert_error (error, G_IO_ERROR, G_IO_ERROR_FAILED);
  g_assert_nonnull (strstr (error->message, "client ID is required"));
  g_assert_cmpint (mesh_minecraft_account_state (account), ==, before);
}
#endif

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
#ifdef MESH_MINECRAFT_HTTP
  g_test_add_func ("/account-task/login", login_flow);
  g_test_add_func ("/account-task/login-rejections", login_rejections);
  g_test_add_func ("/account-task/refresh", refresh_flow);
  g_test_add_func ("/account-task/refresh-preserves-token", refresh_preserves_microsoft_token);
  g_test_add_func ("/account-task/abort-during-verification", abort_during_verification);
  g_test_add_func ("/account-task/busy-and-unconfigured", task_rejections);
#endif
  return g_test_run ();
}
