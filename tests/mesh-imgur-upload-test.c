#include <string.h>

#include "mesh-file-system.h"
#include "mesh-imgur-album-creation.h"
#include "mesh-imgur-upload.h"

#include <libsoup/soup.h>

static void
album_form (void)
{
  g_autoptr (GError) error = NULL;
  g_autoptr (GPtrArray) shots = g_ptr_array_new_with_free_func (g_object_unref);
  g_autoptr (GFile) file = g_file_new_for_path ("screenshot.png");
  g_ptr_array_add (shots, mesh_screenshot_new (file));
  g_assert_null (mesh_imgur_album_form (shots, &error));
  g_assert_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT);
  g_clear_error (&error);
  mesh_screenshot_set_upload (shots->pdata[0], "one", "first", "https://i.imgur.com/1.png");
  g_ptr_array_add (shots, mesh_screenshot_new (file));
  mesh_screenshot_set_upload (shots->pdata[1], "two", "a&b", "https://i.imgur.com/2.png");
  g_autoptr (GBytes) body = mesh_imgur_album_form (shots, &error);
  g_assert_no_error (error);
  const gchar *expected = "deletehashes=first,a%26b&title=Minecraft%20Screenshots&privacy=hidden";
  gsize size;
  const gchar *data = g_bytes_get_data (body, &size);
  g_assert_cmpmem (data, size, expected, strlen (expected));
}

typedef struct
{
  SoupServer *server;
  SoupSession *session;
  GUri *base;
  const gchar *response;
  gchar *authorization;
  gchar *content_type;
  gchar *form;
} ImgurFixture;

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
imgur_server (SoupServer *server, SoupServerMessage *message, const gchar *path, GHashTable *query, gpointer data)
{
  (void) server;
  (void) query;
  ImgurFixture *fixture = data;
  g_assert_cmpstr (soup_server_message_get_method (message), ==, SOUP_METHOD_POST);
  g_assert_true (g_str_equal (path, "/3/upload.json") || g_str_equal (path, "/3/album.json"));
  SoupMessageHeaders *headers = soup_server_message_get_request_headers (message);
  g_free (fixture->authorization);
  fixture->authorization = g_strdup (soup_message_headers_get_one (headers, "Authorization"));
  g_free (fixture->content_type);
  fixture->content_type = g_strdup (soup_message_headers_get_one (headers, "Content-Type"));
  SoupMessageBody *body = soup_server_message_get_request_body (message);
  g_free (fixture->form);
  fixture->form = g_strndup (body->data, body->length);
  soup_server_message_set_status (message, SOUP_STATUS_OK, NULL);
  soup_server_message_set_response (message, "application/json", SOUP_MEMORY_STATIC,
                                    fixture->response, strlen (fixture->response));
}

static gboolean
imgur_begin (ImgurFixture *fixture)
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
  soup_server_add_handler (fixture->server, NULL, imgur_server, fixture, NULL);
  GSList *uris = soup_server_get_uris (fixture->server);
  fixture->base = g_uri_ref (uris->data);
  g_slist_free_full (uris, (GDestroyNotify) g_uri_unref);
  fixture->session = soup_session_new ();
  /* The request-queued hook redirects the validated HTTPS URLs to the local fixture server. */
  g_signal_connect (fixture->session, "request-queued", G_CALLBACK (route_local), fixture->base);
  return TRUE;
}

static void
imgur_end (ImgurFixture *fixture)
{
  soup_server_disconnect (fixture->server);
  g_object_unref (fixture->server);
  g_object_unref (fixture->session);
  g_uri_unref (fixture->base);
  g_free (fixture->authorization);
  g_free (fixture->content_type);
  g_free (fixture->form);
}

static void
remove_screenshot (gchar *path)
{
  g_autofree gchar *directory = g_path_get_dirname (path);
  g_autoptr (GError) error = NULL;
  g_assert_true (mesh_fs_remove (directory, &error));
  g_assert_no_error (error);
  g_free (path);
}

typedef gchar *ScreenshotPath;
G_DEFINE_AUTO_CLEANUP_FREE_FUNC (ScreenshotPath, remove_screenshot, NULL)

static gchar *
write_screenshot (const gchar *text)
{
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-imgur-XXXXXX", &error);
  g_assert_no_error (error);
  g_autofree gchar *path = g_build_filename (root, "screenshot.png", NULL);
  g_autoptr (GBytes) bytes = g_bytes_new (text, strlen (text));
  g_assert_true (mesh_fs_write (path, bytes, &error));
  g_assert_no_error (error);
  return g_steal_pointer (&path);
}

typedef struct
{
  GMainLoop *loop;
  MeshNetResponse *response;
  GError *error;
} NetResult;

static void
net_finished (GObject *source, GAsyncResult *result, gpointer data)
{
  NetResult *state = data;
  state->response = mesh_net_action_run_finish (MESH_NET_ACTION (source), result, &state->error);
  g_main_loop_quit (state->loop);
}

static MeshNetResponse *
run_action (MeshNetAction *action, GError **error)
{
  g_autoptr (GMainLoop) loop = g_main_loop_new (NULL, FALSE);
  NetResult state = { .loop = loop };
  mesh_net_action_run_async (action, NULL, NULL, NULL, net_finished, &state);
  g_main_loop_run (loop);
  if (!state.response)
    {
      g_assert_nonnull (state.error);
      g_propagate_error (error, state.error);
    }
  return state.response;
}

static void
upload (void)
{
  ImgurFixture fixture = {
    .response = "{\"success\":true,\"data\":{\"id\":\"image-id\",\"deletehash\":\"delete-me\","
                "\"link\":\"https://i.imgur.com/image-id.png\"}}",
  };
  if (!imgur_begin (&fixture))
    return;
  g_auto (ScreenshotPath) path = write_screenshot ("screenshot pixels");
  g_autoptr (GFile) file = g_file_new_for_path (path);
  g_autoptr (MeshScreenshot) shot = mesh_screenshot_new (file);
  const MeshImgurOptions options = { .base_uri = "https://api.imgur.com/3", .client_id = "local-test-client", .user_agent = "MeshMC-test" };
  g_autoptr (MeshImgurAction) action = mesh_imgur_upload_new (fixture.session, &options, shot);
  g_assert_nonnull (action);
  g_autoptr (GError) error = NULL;
  g_autoptr (MeshNetResponse) response = run_action (MESH_NET_ACTION (action), &error);
  g_assert_no_error (error);
  g_assert_nonnull (response);
  g_assert_cmpuint (response->http_status, ==, SOUP_STATUS_OK);
  g_assert_cmpstr (response->uri, ==, "https://api.imgur.com/3/upload.json");
  g_assert_false (response->used_local_file);
  g_assert_cmpstr (fixture.authorization, ==, "Client-ID local-test-client");
  g_assert_nonnull (strstr (fixture.content_type, "multipart/form-data"));
  g_assert_nonnull (fixture.form);
  g_assert_cmpstr (mesh_screenshot_imgur_id (shot), ==, "image-id");
  g_assert_cmpstr (mesh_screenshot_delete_hash (shot), ==, "delete-me");
  g_assert_cmpstr (mesh_screenshot_url (shot), ==, "https://i.imgur.com/image-id.png");
  g_assert_cmpstr (mesh_imgur_action_id (action), ==, "image-id");
  g_assert_cmpstr (mesh_imgur_action_delete_hash (action), ==, "delete-me");
  imgur_end (&fixture);
}

static void
upload_rejections (void)
{
  const struct
  {
    const gchar *response;
    GIOErrorEnum error;
  } cases[] = {
    { "{\"success\":false,\"data\":{}}", G_IO_ERROR_FAILED },
    { "{\"success\":true,\"data\":{\"id\":\"\",\"deletehash\":\"hash\"}}", G_IO_ERROR_INVALID_DATA },
    { "{\"success\":true,\"data\":{\"id\":\"id\",\"deletehash\":\"hash\",\"link\":\"ftp://nope.example/x.png\"}}", G_IO_ERROR_INVALID_DATA },
    { "{\"success\":true,\"data\":{}}", G_IO_ERROR_INVALID_DATA },
  };
  ImgurFixture fixture = { .response = cases[0].response };
  if (!imgur_begin (&fixture))
    return;
  g_auto (ScreenshotPath) path = write_screenshot ("screenshot pixels");
  const MeshImgurOptions options = { .base_uri = "https://api.imgur.com/3", .client_id = "local-test-client" };
  for (guint i = 0; i < G_N_ELEMENTS (cases); ++i)
    {
      fixture.response = cases[i].response;
      g_autoptr (GFile) file = g_file_new_for_path (path);
      g_autoptr (MeshScreenshot) shot = mesh_screenshot_new (file);
      g_autoptr (MeshImgurAction) action = mesh_imgur_upload_new (fixture.session, &options, shot);
      g_autoptr (GError) error = NULL;
      g_assert_null (run_action (MESH_NET_ACTION (action), &error));
      g_assert_error (error, G_IO_ERROR, (gint) cases[i].error);
      g_assert_null (mesh_screenshot_imgur_id (shot));
    }
  imgur_end (&fixture);
}

static void
empty_screenshot (void)
{
  g_autoptr (SoupSession) session = soup_session_new ();
  g_auto (ScreenshotPath) path = write_screenshot ("");
  g_autoptr (GFile) file = g_file_new_for_path (path);
  g_autoptr (MeshScreenshot) shot = mesh_screenshot_new (file);
  const MeshImgurOptions options = { .base_uri = "https://api.imgur.com/3", .client_id = "local-test-client" };
  g_autoptr (MeshImgurAction) action = mesh_imgur_upload_new (session, &options, shot);
  g_autoptr (GError) error = NULL;
  g_assert_null (run_action (MESH_NET_ACTION (action), &error));
  g_assert_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA);
}

static void
insecure_url (void)
{
  g_autoptr (SoupSession) session = soup_session_new ();
  g_auto (ScreenshotPath) path = write_screenshot ("screenshot pixels");
  g_autoptr (GFile) file = g_file_new_for_path (path);
  g_autoptr (MeshScreenshot) shot = mesh_screenshot_new (file);
  const MeshImgurOptions options = { .base_uri = "http://insecure.example", .client_id = "local-test-client" };
  g_autoptr (MeshImgurAction) action = mesh_imgur_upload_new (session, &options, shot);
  g_autoptr (GError) error = NULL;
  g_assert_null (run_action (MESH_NET_ACTION (action), &error));
  g_assert_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT);
}

static void
default_endpoint (void)
{
  g_autoptr (SoupSession) session = soup_session_new ();
  g_auto (ScreenshotPath) path = write_screenshot ("screenshot pixels");
  g_autoptr (GFile) file = g_file_new_for_path (path);
  g_autoptr (MeshScreenshot) shot = mesh_screenshot_new (file);
  g_autoptr (MeshImgurAction) action = mesh_imgur_upload_new (session, NULL, shot);
  g_assert_nonnull (action);
  g_assert_cmpstr (mesh_net_action_name (MESH_NET_ACTION (action)), ==, "https://api.imgur.com/3/upload.json");
}

typedef struct
{
  GMainLoop *loop;
  guint completed;
  MeshNetResponse *responses[2];
  GError *errors[2];
} PairResult;

static void
pair_finished (GObject *source, GAsyncResult *result, gpointer data)
{
  PairResult *state = data;
  const guint index = state->completed++;
  state->responses[index] = mesh_net_action_run_finish (MESH_NET_ACTION (source), result, &state->errors[index]);
  if (state->completed == G_N_ELEMENTS (state->responses))
    g_main_loop_quit (state->loop);
}

static void
concurrent_album (void)
{
  ImgurFixture fixture = {
    .response = "{\"success\":true,\"data\":{\"id\":\"album-id\",\"deletehash\":\"album-hash\"}}",
  };
  if (!imgur_begin (&fixture))
    return;
  g_auto (ScreenshotPath) path = write_screenshot ("screenshot pixels");
  g_autoptr (GFile) file = g_file_new_for_path (path);
  g_autoptr (GPtrArray) shots = g_ptr_array_new_with_free_func (g_object_unref);
  for (guint i = 0; i < 2; ++i)
    {
      MeshScreenshot *shot = mesh_screenshot_new (file);
      mesh_screenshot_set_upload (shot, i ? "two" : "one", i ? "a&b" : "first", "https://i.imgur.com/x.png");
      g_ptr_array_add (shots, shot);
    }
  const MeshImgurOptions options = { .base_uri = "https://api.imgur.com/3", .client_id = "local-test-client" };
  g_autoptr (MeshImgurAction) action = mesh_imgur_action_new_album (fixture.session, &options, shots);
  g_assert_nonnull (action);
  g_autoptr (GMainLoop) loop = g_main_loop_new (NULL, FALSE);
  PairResult state = { .loop = loop };
  mesh_net_action_run_async (MESH_NET_ACTION (action), NULL, NULL, NULL, pair_finished, &state);
  mesh_net_action_run_async (MESH_NET_ACTION (action), NULL, NULL, NULL, pair_finished, &state);
  g_main_loop_run (loop);
  g_assert_cmpuint (state.completed, ==, 2);
  guint pending = 0;
  guint succeeded = 0;
  for (guint i = 0; i < 2; ++i)
    {
      if (state.errors[i])
        {
          g_assert_error (state.errors[i], G_IO_ERROR, G_IO_ERROR_PENDING);
          pending++;
        }
      else
        {
          g_assert_nonnull (state.responses[i]);
          g_clear_pointer (&state.responses[i], mesh_net_response_free);
          succeeded++;
        }
      g_clear_error (&state.errors[i]);
    }
  g_assert_cmpuint (pending, ==, 1);
  g_assert_cmpuint (succeeded, ==, 1);
  g_assert_cmpstr (mesh_imgur_action_id (action), ==, "album-id");
  g_assert_cmpstr (mesh_imgur_action_delete_hash (action), ==, "album-hash");
  g_assert_cmpstr (fixture.content_type, ==, "application/x-www-form-urlencoded");
  g_assert_cmpstr (fixture.form, ==, "deletehashes=first,a%26b&title=Minecraft%20Screenshots&privacy=hidden");
  imgur_end (&fixture);
}

gint
main (gint argc, gchar **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add_func ("/imgur/album-form", album_form);
  g_test_add_func ("/imgur/upload", upload);
  g_test_add_func ("/imgur/upload-rejections", upload_rejections);
  g_test_add_func ("/imgur/empty-screenshot", empty_screenshot);
  g_test_add_func ("/imgur/insecure-url", insecure_url);
  g_test_add_func ("/imgur/default-endpoint", default_endpoint);
  g_test_add_func ("/imgur/concurrent-album", concurrent_album);
  return g_test_run ();
}
