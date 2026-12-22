#include "mesh-java-download-task.h"
#include "mesh-java-utils.h"
#include "mesh-json.h"
#include "mesh-zip.h"

typedef struct
{
  SoupServer *server;
  SoupSession *session;
  GUri *uri;
  gchar *root;
  gchar *destination;
  GBytes *archive;
  gchar *manifest;
  guint requests;
} Fixture;

static const gchar executable[] = "fixture java runtime";

static void
serve_runtime (SoupServer *server, SoupServerMessage *message, const gchar *path, GHashTable *query, gpointer data)
{
  (void) server;
  (void) query;
  Fixture *fixture = data;
  ++fixture->requests;
  g_assert_cmpstr (soup_server_message_get_method (message), ==, "GET");
  const gchar *body;
  gsize size;
  if (g_str_equal (path, "/runtime.zip") && fixture->archive)
    body = g_bytes_get_data (fixture->archive, &size);
  else if (g_str_equal (path, "/manifest.json") && fixture->manifest)
    {
      body = fixture->manifest;
      size = strlen (body);
    }
  else if (g_str_equal (path, "/binary"))
    {
      body = executable;
      size = sizeof executable - 1;
    }
  else
    {
      soup_server_message_set_status (message, SOUP_STATUS_NOT_FOUND, NULL);
      return;
    }
  soup_server_message_set_status (message, SOUP_STATUS_OK, NULL);
  soup_server_message_set_response (message, "application/octet-stream", SOUP_MEMORY_COPY, body, size);
}

static void
route_to_fixture (SoupSession *session, SoupMessage *message, Fixture *fixture)
{
  (void) session;
  GUri *remote = soup_message_get_uri (message);
  g_assert_cmpstr (g_uri_get_host (remote), ==, "runtime.example.test");
  g_autoptr (GUri) local = g_uri_build (G_URI_FLAGS_NONE, "http", NULL, g_uri_get_host (fixture->uri),
                                        g_uri_get_port (fixture->uri), g_uri_get_path (remote), NULL, NULL);
  soup_message_set_uri (message, local);
}

static void
fixture_setup (Fixture *fixture, gconstpointer data)
{
  (void) data;
  g_autoptr (GError) error = NULL;
  fixture->server = soup_server_new (NULL, NULL);
  if (!soup_server_listen_local (fixture->server, 0, SOUP_SERVER_LISTEN_IPV4_ONLY, &error))
    {
      g_test_skip (error->message);
      return;
    }
  GSList *uris = soup_server_get_uris (fixture->server);
  fixture->uri = g_uri_ref (uris->data);
  g_slist_free_full (uris, (GDestroyNotify) g_uri_unref);
  soup_server_add_handler (fixture->server, NULL, serve_runtime, fixture, NULL);
  fixture->session = soup_session_new_with_options ("proxy-resolver", NULL, NULL);
  g_signal_connect (fixture->session, "request-queued", G_CALLBACK (route_to_fixture), fixture);
  fixture->root = g_dir_make_tmp ("meshmc-java-download-XXXXXX", &error);
  g_assert_no_error (error);
  fixture->destination = g_build_filename (fixture->root, "installed", NULL);
}

static void
fixture_teardown (Fixture *fixture, gconstpointer data)
{
  (void) data;
  g_clear_object (&fixture->session);
  g_clear_object (&fixture->server);
  g_clear_pointer (&fixture->uri, g_uri_unref);
  g_clear_pointer (&fixture->archive, g_bytes_unref);
  g_free (fixture->manifest);
  g_free (fixture->destination);
  if (fixture->root)
    {
      g_autoptr (GError) error = NULL;
      g_assert_true (mesh_fs_remove (fixture->root, &error));
      g_assert_no_error (error);
    }
  g_free (fixture->root);
}

typedef struct
{
  GMainLoop *loop;
  gchar *java;
  GError *error;
  guint stages;
} Download;

static void
finished (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) source;
  Download *download = data;
  download->java = mesh_java_download_finish (result, &download->error);
  g_main_loop_quit (download->loop);
}

static void
progress (MeshJavaDownloadStage stage, guint index, MeshNetPartState state, guint64 received, gint64 total, gpointer data)
{
  (void) index;
  (void) state;
  (void) received;
  (void) total;
  Download *download = data;
  download->stages |= 1u << stage;
}

static gchar *
install (Fixture *fixture, MeshJavaRuntime *runtime, GCancellable *cancel, guint *stages, GError **error)
{
  g_autoptr (GMainLoop) loop = g_main_loop_new (NULL, FALSE);
  Download download = { .loop = loop };
  mesh_java_download_async (fixture->session, runtime, fixture->destination, cancel, progress, &download, finished, &download);
  g_main_loop_run (loop);
  if (stages)
    *stages = download.stages;
  if (download.error)
    g_propagate_error (error, download.error);
  return download.java;
}

static void
assert_binary (const gchar *path)
{
  g_autoptr (GError) error = NULL;
  g_autofree gchar *contents = NULL;
  g_assert_true (g_file_get_contents (path, &contents, NULL, &error));
  g_assert_no_error (error);
  g_assert_cmpstr (contents, ==, executable);
  g_assert_true (g_file_test (path, G_FILE_TEST_IS_EXECUTABLE));
}

static void
archive_install (Fixture *fixture, gconstpointer data)
{
  if (!fixture->session)
    return;
  gboolean missing_java = GPOINTER_TO_INT (data);
  g_autoptr (GError) error = NULL;
  g_autofree gchar *binary_entry = g_strdup_printf ("jdk/bin/%s", mesh_java_binary_name ());
  g_autoptr (GBytes) binary = g_bytes_new_static (executable, sizeof executable - 1);
  const MeshZipEntry entries[] = {
    { .name = "jdk/bin/", .directory = TRUE },
    { .name = missing_java ? "jdk/README" : binary_entry, .contents = binary },
  };
  g_autofree gchar *zip = g_build_filename (fixture->root, "source.zip", NULL);
  g_assert_true (mesh_zip_write (zip, entries, G_N_ELEMENTS (entries), NULL, NULL, NULL, &error));
  g_assert_no_error (error);
  g_autoptr (GFile) source = g_file_new_for_path (zip);
  fixture->archive = g_file_load_bytes (source, NULL, NULL, &error);
  g_assert_no_error (error);
  g_autofree gchar *checksum = g_compute_checksum_for_bytes (G_CHECKSUM_SHA256, fixture->archive);
  MeshJavaRuntime runtime = {
    .name = "Local archive",
    .url = "https://runtime.example.test/runtime.zip",
    .download_type = "archive",
    .checksum_hash = checksum,
    .checksum_type = "sha256",
  };

  g_autofree gchar *marker = g_build_filename (fixture->destination, "old-installation", NULL);
  g_autoptr (GBytes) old = g_bytes_new_static ("previous", 8);
  g_assert_true (mesh_fs_write (marker, old, &error));
  g_assert_no_error (error);
  guint stages;
  g_autofree gchar *java = install (fixture, &runtime, NULL, &stages, &error);
  g_assert_cmpuint (stages, ==, (1u << MESH_JAVA_DOWNLOAD_ARCHIVE) | (1u << MESH_JAVA_DOWNLOAD_INSTALLING));
  if (missing_java)
    {
      g_assert_null (java);
      g_assert_error (error, G_IO_ERROR, G_IO_ERROR_NOT_FOUND);
      g_assert_true (g_file_test (marker, G_FILE_TEST_IS_REGULAR));
    }
  else
    {
      g_assert_no_error (error);
      g_autofree gchar *expected = g_build_filename (fixture->destination, "jdk", "bin", mesh_java_binary_name (), NULL);
      g_assert_cmpstr (java, ==, expected);
      assert_binary (java);
      g_assert_false (g_file_test (marker, G_FILE_TEST_EXISTS));
    }
}

static void
manifest_install (Fixture *fixture, gconstpointer data)
{
  if (!fixture->session)
    return;
  gboolean bad_checksum = GPOINTER_TO_INT (data);
  g_autoptr (GError) error = NULL;
  g_autofree gchar *digest = bad_checksum ? g_strnfill (40, '0')
                                          : g_compute_checksum_for_string (G_CHECKSUM_SHA1, executable, -1);
  fixture->manifest = g_strdup_printf ("{\"files\":{\"bin\":{\"type\":\"directory\"},"
                                       "\"bin/%s\":{\"type\":\"file\",\"executable\":true,\"downloads\":{"
                                       "\"raw\":{\"url\":\"https://runtime.example.test/binary\",\"sha1\":\"%s\",\"size\":%zu}}},"
                                       "\"bin/alias\":{\"type\":\"link\",\"target\":\"%s\"}}}",
                                       mesh_java_binary_name (), digest, sizeof executable - 1, mesh_java_binary_name ());
  g_autofree gchar *marker = g_build_filename (fixture->destination, "old-installation", NULL);
  g_autoptr (GBytes) old = g_bytes_new_static ("previous", 8);
  g_assert_true (mesh_fs_write (marker, old, &error));
  g_assert_no_error (error);

  MeshJavaRuntime runtime = { .name = "Local manifest", .url = "https://runtime.example.test/manifest.json", .download_type = "manifest" };
  guint stages;
  g_autofree gchar *java = install (fixture, &runtime, NULL, &stages, &error);
  guint expected_stages = (1u << MESH_JAVA_DOWNLOAD_MANIFEST) | (1u << MESH_JAVA_DOWNLOAD_FILES);
  if (bad_checksum)
    {
      g_assert_null (java);
      g_assert_error (error, G_IO_ERROR, G_IO_ERROR_FAILED);
      g_autofree gchar *contents = NULL;
      g_assert_true (g_file_get_contents (marker, &contents, NULL, NULL));
      g_assert_cmpstr (contents, ==, "previous");
    }
  else
    {
      g_assert_no_error (error);
      g_autofree gchar *expected = g_build_filename (fixture->destination, "bin", mesh_java_binary_name (), NULL);
      g_assert_cmpstr (java, ==, expected);
      assert_binary (java);
      g_autofree gchar *alias = g_build_filename (fixture->destination, "bin", "alias", NULL);
      g_autofree gchar *contents = NULL;
      g_assert_true (g_file_get_contents (alias, &contents, NULL, NULL));
      g_assert_cmpstr (contents, ==, executable);
      g_assert_false (g_file_test (marker, G_FILE_TEST_EXISTS));
      expected_stages |= 1u << MESH_JAVA_DOWNLOAD_INSTALLING;
    }
  g_assert_cmpuint (stages, ==, expected_stages);
  g_assert_cmpuint (fixture->requests, >=, 2);
}

static void
invalid_download (Fixture *fixture, gconstpointer data)
{
  if (!fixture->session)
    return;
  const MeshJavaRuntime *input = data;
  MeshJavaRuntime runtime = *input;
  g_autoptr (GError) error = NULL;
  g_autofree gchar *java = install (fixture, &runtime, NULL, NULL, &error);
  g_assert_null (java);
  g_assert_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA);
  g_assert_cmpuint (fixture->requests, ==, 0);
  g_assert_false (g_file_test (fixture->destination, G_FILE_TEST_EXISTS));
}

static void
cancelled_install (Fixture *fixture, gconstpointer data)
{
  (void) data;
  if (!fixture->session)
    return;
  MeshJavaRuntime runtime = { .url = "https://runtime.example.test/manifest.json", .download_type = "manifest" };
  g_autoptr (GCancellable) cancel = g_cancellable_new ();
  g_cancellable_cancel (cancel);
  g_autoptr (GError) error = NULL;
  g_autofree gchar *java = install (fixture, &runtime, cancel, NULL, &error);
  g_assert_null (java);
  g_assert_error (error, G_IO_ERROR, G_IO_ERROR_CANCELLED);
  g_assert_cmpuint (fixture->requests, ==, 0);
}

static void
mojang_catalog (void)
{
  const gchar *sha1 = "0123456789abcdef0123456789abcdef01234567";
  g_autofree gchar *json = g_strdup_printf (
      "{\"linux\":{\"jre-legacy\":[{\"version\":{\"name\":\"8u202\"},"
      "\"manifest\":{\"url\":\"https://example.test/legacy.json\",\"sha1\":\"%s\"}}],"
      "\"java-runtime-delta\":[{\"version\":{\"name\":\"21.0.13.1-2\"},"
      "\"manifest\":{\"url\":\"https://example.test/delta.json\",\"sha1\":\"%s\"}}]},"
      "\"mac-os-arm64\":{\"jre-legacy\":[]},\"mac-os\":{\"jre-legacy\":[{\"version\":{\"name\":\"1.8.0_74-cacert462b08\"},"
      "\"manifest\":{\"url\":\"https://example.test/intel-legacy.json\",\"sha1\":\"%s\"}}]}}",
      sha1, sha1, sha1);
  g_autoptr (GBytes) bytes = g_bytes_new_static (json, strlen (json));
  g_autoptr (GError) error = NULL;
  g_autoptr (JsonNode) root = mesh_json_parse (bytes, TRUE, &error);
  g_assert_no_error (error);
  g_autoptr (GPtrArray) builds = mesh_java_runtime_parse_mojang (root, "linux", &error);
  g_assert_no_error (error);
  g_assert_cmpuint (builds->len, ==, 2);
  MeshJavaRuntime *old = builds->pdata[0], *modern = builds->pdata[1];
  g_assert_cmpint (old->version.major, ==, 8);
  g_assert_cmpint (old->version.security, ==, 202);
  g_assert_cmpstr (modern->checksum_type, ==, "sha1");
  g_assert_cmpstr (modern->checksum_hash, ==, sha1);
  g_autofree gchar *version = mesh_java_runtime_format_version (&modern->version);
  g_assert_cmpstr (version, ==, "21.0.13.1+2");
  g_autoptr (GArray) majors = mesh_java_runtime_index_from_builds (builds);
  g_assert_cmpuint (majors->len, ==, 2);
  g_assert_cmpint (g_array_index (majors, gint, 0), ==, 21);
  g_autoptr (GPtrArray) arm = mesh_java_runtime_parse_mojang (root, "mac-os-arm64", &error);
  g_assert_no_error (error);
  g_assert_cmpuint (arm->len, ==, 0);
  g_autoptr (GPtrArray) catalog = mesh_java_runtime_parse_mojang_catalog (root, "mac-os-arm64", &error);
  g_assert_no_error (error);
  g_assert_cmpuint (catalog->len, ==, 1);
  const MeshJavaRuntime *intel = catalog->pdata[0];
  g_assert_cmpstr (intel->runtime_os, ==, "mac-os-x64");
  g_assert_cmpint (intel->version.major, ==, 8);
  g_assert_cmpint (intel->version.security, ==, 74);
}

gint
main (gint argc, gchar **argv)
{
  g_test_init (&argc, &argv, NULL);
  static const MeshJavaRuntime insecure = { .url = "http://runtime.example.test/manifest.json", .download_type = "manifest" };
  static const MeshJavaRuntime no_checksum = { .url = "https://runtime.example.test/runtime.zip", .download_type = "archive" };
  static const MeshJavaRuntime bad_checksum = {
    .url = "https://runtime.example.test/runtime.zip",
    .checksum_type = "sha256",
    .checksum_hash = "bad",
  };
  g_test_add ("/java-download/archive", Fixture, NULL, fixture_setup, archive_install, fixture_teardown);
  g_test_add ("/java-download/archive-without-java", Fixture, GINT_TO_POINTER (TRUE), fixture_setup, archive_install, fixture_teardown);
  g_test_add ("/java-download/manifest", Fixture, NULL, fixture_setup, manifest_install, fixture_teardown);
  g_test_add ("/java-download/preserves-installation-on-checksum-error", Fixture, GINT_TO_POINTER (TRUE), fixture_setup, manifest_install, fixture_teardown);
  g_test_add ("/java-download/insecure-url", Fixture, &insecure, fixture_setup, invalid_download, fixture_teardown);
  g_test_add ("/java-download/missing-checksum", Fixture, &no_checksum, fixture_setup, invalid_download, fixture_teardown);
  g_test_add ("/java-download/invalid-checksum", Fixture, &bad_checksum, fixture_setup, invalid_download, fixture_teardown);
  g_test_add ("/java-download/cancelled", Fixture, NULL, fixture_setup, cancelled_install, fixture_teardown);
  g_test_add_func ("/java-download/mojang-catalog", mojang_catalog);
  return g_test_run ();
}
