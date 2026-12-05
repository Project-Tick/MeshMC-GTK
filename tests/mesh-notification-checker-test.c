#include "mesh-file-system.h"
#include "mesh-notification-checker.h"

#ifdef MESH_NOTIFICATION_HTTP
#include <libsoup/soup.h>
#endif

static const gchar feed[] =
    "[{\"id\":1,\"message\":\"Default applies\"},"
    "{\"id\":2,\"message\":\"Bound includes all 1.2.x\",\"channel\":\"develop\",\"platform\":\"linux\",\"from\":\"1.2.8\",\"to\":\"1.2\",\"type\":\"warning\"},"
    "{\"id\":3,\"message\":\"Information\",\"from\":\"1.2.9\",\"to\":\"1.2.9\",\"type\":\"information\"},"
    "{\"id\":4,\"message\":\"Wrong platform\",\"platform\":\"windows\"},"
    "{\"id\":5,\"message\":\"Wrong channel\",\"channel\":\"stable\"},"
    "{\"id\":6,\"message\":\"Too old\",\"to\":\"1.2.8\"},"
    "{\"id\":7,\"message\":\"Too new\",\"from\":\"1.3\"},"
    "{\"id\":8,\"message\":\"Unknown type\",\"type\":\"unknown\"}]";

static void
target_filter (void)
{
  g_autoptr (GBytes) bytes = g_bytes_new_static (feed, sizeof feed - 1);
  const MeshNotificationOptions target = { .platform = "linux", .version = "1.2.9" };
  g_autoptr (GError) error = NULL;
  g_autoptr (GPtrArray) entries = mesh_notification_parse (bytes, &target, &error);
  g_assert_no_error (error);
  g_assert_cmpuint (entries->len, ==, 3);
  for (guint i = 0; i < entries->len; ++i)
    {
      MeshNotificationEntry *entry = entries->pdata[i];
      g_assert_cmpint (mesh_notification_entry_id (entry), ==, i + 1);
      g_assert_cmpint (mesh_notification_entry_severity (entry), ==, i);
    }
  g_assert_cmpstr (mesh_notification_entry_message (entries->pdata[1]), ==, "Bound includes all 1.2.x");
}

static void
invalid_feed (void)
{
  static const gchar broken[] = "[{\"id\":1,\"message\":\"Good\"},{\"id\":\"bad\",\"message\":\"not a valid entry\"}]";
  g_autoptr (GBytes) bytes = g_bytes_new_static (broken, sizeof broken - 1);
  g_autoptr (GError) error = NULL;
  g_autoptr (GPtrArray) entries = mesh_notification_parse (bytes, NULL, &error);
  g_assert_null (entries);
  g_assert_nonnull (error);
}

#ifdef MESH_NOTIFICATION_HTTP
typedef struct
{
  GMainLoop *loop;
  GError *error;
  gboolean success;
} Result;

static void
finished (GObject *source, GAsyncResult *response, gpointer data)
{
  Result *result = data;
  result->success = mesh_notification_checker_check_finish (MESH_NOTIFICATION_CHECKER (source), response, &result->error);
  g_main_loop_quit (result->loop);
}

static void
refresh (MeshNotificationChecker *checker, Result *result)
{
  g_clear_error (&result->error);
  mesh_notification_checker_check_async (checker, NULL, finished, result);
  g_assert_true (mesh_notification_checker_loading (checker));
  g_main_loop_run (result->loop);
  g_assert_false (mesh_notification_checker_loading (checker));
}

static void
cache_and_retry (void)
{
  g_autoptr (GError) error = NULL;
  g_autofree gchar *directory = g_dir_make_tmp ("meshmc-notifications-XXXXXX", &error);
  g_assert_no_error (error);
  g_autofree gchar *source = g_build_filename (directory, "alerts.json", NULL);
  g_autofree gchar *index = g_build_filename (directory, "cache.json", NULL);
  g_autofree gchar *cache_root = g_build_filename (directory, "cache", NULL);
  g_autofree gchar *uri = g_filename_to_uri (source, NULL, &error);
  g_assert_no_error (error);
  g_assert_true (g_file_set_contents (source, feed, -1, &error));
  g_assert_no_error (error);

  const MeshNotificationOptions options = { .uri = uri, .platform = "linux", .version = "1.2.9" };
  g_autoptr (SoupSession) session = soup_session_new ();
  g_autoptr (MeshHttpCache) cache = mesh_http_cache_new (index);
  mesh_http_cache_add_base (cache, "root", cache_root);
  g_autoptr (MeshNotificationChecker) checker = mesh_notification_checker_new (session, cache, &options);
  GListModel *model = mesh_notification_checker_entries (checker);
  g_autoptr (GMainLoop) loop = g_main_loop_new (NULL, FALSE);
  Result result = { .loop = loop };
  refresh (checker, &result);
  g_assert_true (result.success);
  g_assert_no_error (result.error);
  g_assert_cmpuint (g_list_model_get_n_items (model), ==, 3);

  g_assert_true (g_file_set_contents (source, "{}", -1, &error));
  g_assert_no_error (error);
  refresh (checker, &result);
  g_assert_false (result.success);
  g_assert_nonnull (result.error);
  g_assert_cmpuint (g_list_model_get_n_items (model), ==, 3);

  g_autofree gchar *digest = g_compute_checksum_for_string (G_CHECKSUM_SHA256, uri, -1);
  g_autofree gchar *resource = g_strdup_printf ("notifications-%s.json", digest);
  g_autofree gchar *cached = g_build_filename (cache_root, resource, NULL);
  g_autofree gchar *stored = NULL;
  g_assert_true (g_file_get_contents (cached, &stored, NULL, &error));
  g_assert_no_error (error);
  g_assert_cmpstr (stored, ==, feed);

  g_assert_true (g_file_set_contents (source, "[]", -1, &error));
  g_assert_no_error (error);
  refresh (checker, &result);
  g_assert_true (result.success);
  g_assert_no_error (result.error);
  g_assert_cmpuint (g_list_model_get_n_items (model), ==, 0);
  g_clear_object (&checker);
  g_clear_object (&cache);
  g_assert_true (mesh_fs_remove (directory, &error));
  g_assert_no_error (error);
}
#endif

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add_func ("/notifications/target-filter", target_filter);
  g_test_add_func ("/notifications/invalid-feed", invalid_feed);
#ifdef MESH_NOTIFICATION_HTTP
  g_test_add_func ("/notifications/cache-and-retry", cache_and_retry);
#endif
  return g_test_run ();
}
