#include "mesh-file-sink.h"
#include "mesh-file-system.h"
#include "mesh-http-meta-cache.h"
#include "mesh-mirrors.h"
#include "mesh-net-job.h"
#include "mesh-sequential-task.h"

static void
legacy_http_cache (void)
{
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-legacy-cache-XXXXXX", &error);
  g_assert_no_error (error);
  g_autofree gchar *legacy = g_build_filename (root, "metacache", NULL);
  g_autoptr (MeshHttpCache) cache = mesh_http_cache_new (legacy);
  mesh_http_cache_add_base (cache, "general", root);
  g_autoptr (MeshCacheEntry) entry = mesh_http_cache_resolve (cache, "general", "payload", NULL);
  g_autoptr (GBytes) body = g_bytes_new_static ("test", 4);
  g_assert_true (mesh_fs_write (mesh_cache_entry_path (entry), body, &error));
  g_autofree gchar *md5 = g_compute_checksum_for_bytes (G_CHECKSUM_MD5, body);
  g_assert_true (mesh_http_cache_update (cache, entry, md5, "qt", NULL));
  g_assert_true (mesh_http_cache_save (cache, &error));
  g_assert_no_error (error);
  g_clear_pointer (&entry, mesh_cache_entry_unref);
  g_clear_object (&cache);

  cache = mesh_http_cache_new_for_data_dir (root);
  mesh_http_cache_add_base (cache, "general", root);
  g_assert_true (mesh_http_cache_load (cache, &error));
  g_assert_no_error (error);
  entry = mesh_http_cache_resolve (cache, "general", "payload", "qt");
  g_assert_false (mesh_cache_entry_is_stale (entry));
  g_assert_true (mesh_http_cache_update (cache, entry, md5, "gtk", NULL));
  g_assert_true (mesh_http_cache_save (cache, &error));
  g_assert_no_error (error);
  g_autofree gchar *updated = g_build_filename (root, "cache", "http-index.json", NULL);
  g_assert_true (g_file_test (updated, G_FILE_TEST_IS_REGULAR));
  g_clear_object (&cache);
  cache = mesh_http_cache_new_for_data_dir (root);
  mesh_http_cache_add_base (cache, "general", root);
  g_assert_true (mesh_http_cache_load (cache, &error));
  g_autoptr (MeshCacheEntry) gtk = mesh_http_cache_get (cache, "general", "payload");
  g_assert_cmpstr (mesh_cache_entry_etag (gtk), ==, "gtk");

  g_autoptr (MeshHttpCache) original = mesh_http_cache_new (legacy);
  mesh_http_cache_add_base (original, "general", root);
  g_assert_true (mesh_http_cache_load (original, &error));
  g_autoptr (MeshCacheEntry) qt = mesh_http_cache_get (original, "general", "payload");
  g_assert_cmpstr (mesh_cache_entry_etag (qt), ==, "qt");
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

static void
cache_payload_changes (gconstpointer data)
{
  const gboolean changed = GPOINTER_TO_INT (data);
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-cache-payload-XXXXXX", &error);
  g_assert_no_error (error);
  g_autofree gchar *index = g_build_filename (root, "index.json", NULL);
  g_autofree gchar *file = g_build_filename (root, "payload", NULL);
  g_autoptr (GFile) path = g_file_new_for_path (file);
  g_autoptr (MeshHttpCache) cache = mesh_http_cache_new (index);
  mesh_http_cache_add_base (cache, "general", root);
  g_autoptr (MeshCacheEntry) original = mesh_http_cache_resolve (cache, "general", "payload", NULL);
  g_autoptr (GBytes) bytes = g_bytes_new_static ("original", 8);
  g_assert_true (mesh_fs_write (file, bytes, &error));
  g_autofree gchar *md5 = g_compute_checksum_for_bytes (G_CHECKSUM_MD5, bytes);
  g_assert_true (mesh_http_cache_update (cache, original, md5, "etag", NULL));
  if (changed)
    {
      g_autoptr (GBytes) replacement = g_bytes_new_static ("modified", 8);
      g_assert_true (mesh_fs_write (file, replacement, &error));
    }
  g_assert_true (g_file_set_attribute_uint64 (path, G_FILE_ATTRIBUTE_TIME_MODIFIED, 946684800,
                                              G_FILE_QUERY_INFO_NONE, NULL, &error));
  g_assert_no_error (error);
  g_autoptr (MeshCacheEntry) observed = mesh_http_cache_resolve (cache, "general", "payload", "etag");
  g_assert_cmpint (mesh_cache_entry_is_stale (observed), ==, changed);
  g_assert_cmpint (observed == original, ==, !changed);
  g_assert_true (mesh_http_cache_save (cache, &error));
  g_assert_no_error (error);
  g_clear_object (&cache);
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

static void
cache_evicts_payload_metadata (void)
{
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-cache-evict-XXXXXX", &error);
  g_assert_no_error (error);
  g_autofree gchar *index = g_build_filename (root, "index.json", NULL);
  g_autoptr (MeshHttpCache) cache = mesh_http_cache_new (index);
  mesh_http_cache_add_base (cache, "general", root);
  g_autoptr (MeshCacheEntry) entry = mesh_http_cache_resolve (cache, "general", "payload", NULL);
  g_autoptr (GBytes) bytes = g_bytes_new_static ("kept", 4);
  g_assert_true (mesh_fs_write (mesh_cache_entry_path (entry), bytes, &error));
  g_assert_true (mesh_http_cache_update (cache, entry, NULL, "etag", NULL));
  g_assert_true (mesh_http_cache_save (cache, &error));
  mesh_http_cache_evict (cache, entry);
  g_assert_true (mesh_cache_entry_is_stale (entry));
  g_assert_true (mesh_http_cache_save (cache, &error));
  g_assert_no_error (error);
  g_clear_object (&cache);
  cache = mesh_http_cache_new (index);
  mesh_http_cache_add_base (cache, "general", root);
  g_assert_true (mesh_http_cache_load (cache, &error));
  g_assert_no_error (error);
  g_assert_null (mesh_http_cache_get (cache, "general", "payload"));
  g_autoptr (GBytes) on_disk = mesh_fs_read (mesh_cache_entry_path (entry), &error);
  g_assert_no_error (error);
  g_assert_true (g_bytes_equal (on_disk, bytes));
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

static void
cache_recovers_after_bad_index (void)
{
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-cache-rebuild-XXXXXX", &error);
  g_assert_no_error (error);
  g_autofree gchar *index = g_build_filename (root, "index.json", NULL);
  g_assert_true (g_file_set_contents (index, "{\"version\":\"old\"}", -1, &error));
  g_autoptr (MeshHttpCache) cache = mesh_http_cache_new (index);
  mesh_http_cache_add_base (cache, "general", root);
  g_assert_false (mesh_http_cache_load (cache, &error));
  g_assert_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA);
  g_clear_error (&error);
  g_autoptr (MeshCacheEntry) entry = mesh_http_cache_resolve (cache, "general", "payload", NULL);
  g_assert_true (mesh_cache_entry_is_stale (entry));
  g_autoptr (GBytes) bytes = g_bytes_new_static ("rebuilt", 7);
  g_assert_true (mesh_fs_write (mesh_cache_entry_path (entry), bytes, &error));
  g_assert_true (mesh_http_cache_update (cache, entry, NULL, "new-tag", NULL));
  g_assert_true (mesh_http_cache_save (cache, &error));
  g_assert_no_error (error);
  g_clear_object (&cache);
  cache = mesh_http_cache_new (index);
  mesh_http_cache_add_base (cache, "general", root);
  g_assert_true (mesh_http_cache_load (cache, &error));
  g_assert_no_error (error);
  g_autoptr (MeshCacheEntry) verified = mesh_http_cache_resolve (cache, "general", "payload", "new-tag");
  g_assert_false (mesh_cache_entry_is_stale (verified));
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

static void
assert_bytes (GBytes *bytes, const gchar *expected)
{
  g_assert_nonnull (bytes);
  gsize length;
  const gchar *text = g_bytes_get_data (bytes, &length);
  g_assert_cmpmem (text, length, expected, strlen (expected));
}

static void
reverse_group (GPtrArray *group)
{
  for (guint i = 0; i < group->len / 2; ++i)
    {
      gpointer first = group->pdata[i];
      group->pdata[i] = group->pdata[group->len - 1 - i];
      group->pdata[group->len - 1 - i] = first;
    }
}

static void
mirrors (void)
{
  g_autoptr (MeshMirrors) list = mesh_mirrors_new ();
  const gchar *site[] = { "https://main.example/", "https://copy.example/", NULL };
  const gchar *const *sites[] = { site, NULL };
  mesh_mirrors_set_sites (list, sites);
  g_auto (GStrv) basic = mesh_mirrors_candidates (list, "https://copy.example/a%20b/c?d=1");
  g_assert_cmpstr (basic[0], ==, "https://main.example/a%20b/c?d=1");
  g_assert_cmpstr (basic[1], ==, "https://copy.example/a%20b/c?d=1");
  g_assert_null (basic[2]);

  const gchar *priority[] = { "https://a.example/", NULL };
  const gchar *secondary[] = { "https://b.example/", "https://copy.example/", NULL };
  const gchar *const *groups[] = { priority, secondary, NULL };
  mesh_mirrors_set_shuffle (list, reverse_group);
  mesh_mirrors_set_list (list, site[0], groups);
  g_auto (GStrv) candidates = mesh_mirrors_candidates (list, "https://b.example/x");
  g_assert_cmpstr (candidates[0], ==, "https://a.example/x");
  g_assert_cmpstr (candidates[1], ==, "https://copy.example/x");
  g_assert_cmpstr (candidates[2], ==, "https://b.example/x");
  g_assert_cmpstr (candidates[3], ==, "https://main.example/x");
  g_assert_null (candidates[4]);

  mesh_mirrors_mark_unreachable (list, "https://a.example/y");
  g_auto (GStrv) reordered = mesh_mirrors_candidates (list, "https://main.example/x");
  g_assert_cmpstr (reordered[0], ==, "https://copy.example/x");
  g_assert_cmpstr (reordered[3], ==, "https://a.example/x");
  mesh_mirrors_set_list (list, site[0], NULL);
  g_auto (GStrv) reset = mesh_mirrors_candidates (list, "https://main.example/x");
  g_assert_cmpstr (reset[0], ==, "https://main.example/x");
  g_assert_cmpstr (reset[1], ==, "https://copy.example/x");
  g_assert_null (reset[2]);
}

static void
file_sink (void)
{
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-net-sink-XXXXXX", &error);
  g_assert_no_error (error);
  g_autofree gchar *file = g_build_filename (root, "destination", NULL);
  g_autoptr (GBytes) previous = g_bytes_new_static ("old", 3);
  g_autoptr (GBytes) incoming = g_bytes_new_static ("new", 3);
  g_assert_true (mesh_fs_write (file, previous, &error));

  g_autoptr (MeshNetSink) sink = mesh_net_sink_for_file (file, &error);
  g_assert_no_error (error);
  g_assert_true (mesh_net_sink_write (sink, incoming, NULL, &error));
  g_autoptr (GCancellable) cancelled = g_cancellable_new ();
  g_cancellable_cancel (cancelled);
  g_assert_false (mesh_net_sink_commit (sink, cancelled, NULL, &error));
  g_assert_error (error, G_IO_ERROR, G_IO_ERROR_CANCELLED);
  g_clear_error (&error);
  g_clear_pointer (&sink, mesh_net_sink_free);
  g_autoptr (GBytes) disk = mesh_fs_read (file, &error);
  g_assert_no_error (error);
  assert_bytes (disk, "old");

  sink = mesh_net_sink_for_file (file, &error);
  g_assert_no_error (error);
  g_assert_true (mesh_net_sink_write (sink, incoming, NULL, &error));
  g_assert_true (mesh_net_sink_commit (sink, NULL, NULL, &error));
  g_clear_pointer (&disk, g_bytes_unref);
  disk = mesh_fs_read (file, &error);
  g_assert_no_error (error);
  assert_bytes (disk, "new");
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

static void
http_cache (void)
{
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-http-cache-XXXXXX", &error);
  g_assert_no_error (error);
  g_autofree gchar *index = g_build_filename (root, "index.json", NULL);
  g_autoptr (MeshHttpCache) cache = mesh_http_cache_new (index);
  mesh_http_cache_add_base (cache, "base", root);
  g_assert_null (mesh_http_cache_resolve (cache, "base", "../outside", NULL));
  g_autoptr (MeshCacheEntry) entry = mesh_http_cache_resolve (cache, "base", "file", NULL);
  g_assert_true (mesh_cache_entry_is_stale (entry));
  g_autoptr (GBytes) body = g_bytes_new_static ("payload", 7);
  g_assert_true (mesh_fs_write (mesh_cache_entry_path (entry), body, &error));
  g_autofree gchar *md5 = g_compute_checksum_for_bytes (G_CHECKSUM_MD5, body);
  g_assert_true (mesh_http_cache_update (cache, entry, md5, "tag", "Sun, 06 Nov 1994 08:49:37 GMT"));
  g_assert_false (mesh_cache_entry_is_stale (entry));
  g_assert_true (mesh_http_cache_save (cache, &error));
  g_assert_no_error (error);
  g_clear_object (&cache);

  cache = mesh_http_cache_new (index);
  mesh_http_cache_add_base (cache, "base", root);
  g_assert_true (mesh_http_cache_load (cache, &error));
  g_assert_no_error (error);
  g_autoptr (MeshCacheEntry) loaded = mesh_http_cache_resolve (cache, "base", "file", "tag");
  g_assert_false (mesh_cache_entry_is_stale (loaded));
  g_assert_cmpstr (mesh_cache_entry_last_modified (loaded), ==, "Sun, 06 Nov 1994 08:49:37 GMT");
  g_autoptr (MeshCacheEntry) refused = mesh_http_cache_resolve (cache, "base", "file", "different-tag");
  g_assert_true (mesh_cache_entry_is_stale (refused));
  g_assert_true (mesh_http_cache_save (cache, &error));
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

typedef struct
{
  GMainLoop *loop;
  GError *error;
  GPtrArray *responses;
  gchar **failed;
  guint concurrent;
  guint peak;
  guint running_steps;
  guint finished_steps;
} BatchResult;

typedef struct
{
  MeshNetAction parent;
  BatchResult *batch;
  guint times;
  guint failures;
} TestAction;

typedef MeshNetActionClass TestActionClass;
G_DEFINE_TYPE (TestAction, test_action, MESH_TYPE_NET_ACTION)

static void
fake_run (MeshNetAction *action, GCancellable *cancellable, MeshNetProgress progress, gpointer progress_data, GAsyncReadyCallback callback, gpointer data)
{
  TestAction *test = (TestAction *) action;
  g_autoptr (GTask) task = g_task_new (action, cancellable, callback, data);
  g_task_set_source_tag (task, fake_run);
  ++test->times;
  ++test->batch->concurrent;
  test->batch->peak = MAX (test->batch->peak, test->batch->concurrent);
  progress (1, 2, progress_data);
  if (test->times <= test->failures)
    {
      g_task_return_new_error (task, G_IO_ERROR, G_IO_ERROR_FAILED, "Transient test error");
      return;
    }
  MeshNetResponse *response = g_new0 (MeshNetResponse, 1);
  response->body = g_bytes_new_static ("done", 4);
  g_task_return_pointer (task, response, (GDestroyNotify) mesh_net_response_free);
}

static MeshNetResponse *
fake_finish (MeshNetAction *action, GAsyncResult *result, GError **error)
{
  TestAction *test = (TestAction *) action;
  --test->batch->concurrent;
  return g_task_propagate_pointer (G_TASK (result), error);
}

static const gchar *
fake_name (MeshNetAction *action)
{
  (void) action;
  return "test-action";
}

static void
test_action_class_init (TestActionClass *klass)
{
  klass->name = fake_name;
  klass->run_async = fake_run;
  klass->run_finish = fake_finish;
}

static void
test_action_init (TestAction *action)
{
  (void) action;
}

static void
batch_done (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) source;
  BatchResult *batch = data;
  batch->responses = mesh_net_job_run_finish (result, &batch->failed, &batch->error);
  g_main_loop_quit (batch->loop);
}

static void
batch_step (MeshTask *task, const MeshTaskStepProgress *step, BatchResult *batch)
{
  g_autoptr (GPtrArray) steps = mesh_task_steps (task);
  g_assert_cmpuint (steps->len, <=, 6);
  g_assert_cmpstr (step->status, ==, "test-action");
  if (step->state == MESH_TASK_RUNNING && step->total > 0)
    {
      g_assert_cmpint (step->current, ==, 1);
      g_assert_cmpstr (step->details, ==, "1 bytes of 2 bytes");
      ++batch->running_steps;
    }
  else if (step->state != MESH_TASK_RUNNING)
    ++batch->finished_steps;
}

static void
batch (void)
{
  g_autoptr (GMainLoop) loop = g_main_loop_new (NULL, FALSE);
  BatchResult result = { .loop = loop };
  g_autoptr (GPtrArray) actions = g_ptr_array_new_with_free_func (g_object_unref);
  for (guint i = 0; i < 8; ++i)
    {
      TestAction *action = g_object_new (test_action_get_type (), NULL);
      action->batch = &result;
      action->failures = i ? 0 : 3;
      g_ptr_array_add (actions, action);
    }
  g_autoptr (MeshSequentialTask) owner = mesh_sequential_task_new ();
  g_signal_connect (owner, "step-progress", G_CALLBACK (batch_step), &result);
  mesh_net_job_run_with_steps_async (MESH_TASK (owner), "test downloads", actions, NULL, NULL, NULL, batch_done, &result);
  g_main_loop_run (loop);
  g_assert_no_error (result.error);
  g_assert_cmpuint (result.peak, ==, 6);
  g_assert_cmpuint (result.running_steps, ==, 11);
  g_assert_cmpuint (result.finished_steps, ==, 11);
  g_autoptr (GPtrArray) remaining = mesh_task_steps (MESH_TASK (owner));
  g_assert_cmpuint (remaining->len, ==, 0);
  g_assert_cmpuint (((TestAction *) actions->pdata[0])->times, ==, 4);
  g_assert_cmpuint (result.responses->len, ==, actions->len);
  for (guint i = 0; i < result.responses->len; ++i)
    assert_bytes (((MeshNetResponse *) result.responses->pdata[i])->body, "done");
  g_assert_null (result.failed[0]);
  g_ptr_array_unref (result.responses);
  g_strfreev (result.failed);

  result = (BatchResult){ .loop = loop };
  g_autoptr (GCancellable) cancellable = g_cancellable_new ();
  g_cancellable_cancel (cancellable);
  mesh_net_job_run_async ("cancel downloads", actions, cancellable, NULL, NULL, batch_done, &result);
  g_main_loop_run (loop);
  g_assert_error (result.error, G_IO_ERROR, G_IO_ERROR_CANCELLED);
  g_assert_null (result.responses);
  g_clear_error (&result.error);
  g_strfreev (result.failed);

  result = (BatchResult){ .loop = loop };
  TestAction *action = actions->pdata[0];
  action->times = 0;
  action->failures = 4;
  mesh_net_job_run_async ("failed downloads", actions, NULL, NULL, NULL, batch_done, &result);
  g_main_loop_run (loop);
  g_assert_error (result.error, G_IO_ERROR, G_IO_ERROR_FAILED);
  g_assert_nonnull (strstr (result.error->message, "test-action: Transient test error"));
  g_assert_null (result.responses);
  g_assert_cmpstr (result.failed[0], ==, "test-action");
  g_assert_null (result.failed[1]);
  g_clear_error (&result.error);
  g_strfreev (result.failed);
}

#ifdef MESH_TEST_HTTP
#include "mesh-download.h"
#include "mesh-json-post.h"

typedef struct
{
  SoupServer *server;
  gchar *base;
  SoupServerMessage *paused;
  guint requests;
  gboolean secondary;
  const gchar *remove_before_revalidate;
} TestServer;

static void
server_handler (SoupServer *server, SoupServerMessage *message, const gchar *path, GHashTable *query, gpointer data)
{
  (void) server;
  (void) query;
  TestServer *test = data;
  ++test->requests;
  if (g_str_equal (path, "/stall"))
    {
      test->paused = g_object_ref (message);
      soup_server_message_pause (message);
      return;
    }
  if (g_str_equal (path, "/redirect"))
    {
      soup_server_message_set_redirect (message, SOUP_STATUS_FOUND, "/hello");
      return;
    }
  if (g_str_equal (path, "/post"))
    {
      SoupMessageBody *body = soup_server_message_get_request_body (message);
      g_assert_cmpstr (soup_server_message_get_method (message), ==, "POST");
      g_assert_cmpmem (body->data, body->length, "{}", 2);
      SoupMessageHeaders *headers = soup_server_message_get_request_headers (message);
      g_assert_null (soup_message_headers_get_one (headers, "x-api-key"));
      g_assert_null (soup_message_headers_get_one (headers, "X-Auth-Token"));
      soup_server_message_set_status (message, SOUP_STATUS_OK, NULL);
      soup_server_message_set_response (message, "application/json", SOUP_MEMORY_STATIC, "{\"ok\":true}", 11);
      return;
    }
  if (g_str_equal (path, "/cache"))
    {
      SoupMessageHeaders *incoming = soup_server_message_get_request_headers (message);
      SoupMessageHeaders *outgoing = soup_server_message_get_response_headers (message);
      soup_message_headers_replace (outgoing, "ETag", "\"cache-tag\"");
      if (g_strcmp0 (soup_message_headers_get_one (incoming, "If-None-Match"), "\"cache-tag\"") == 0)
        {
          if (test->remove_before_revalidate)
            {
              g_autoptr (GError) error = NULL;
              g_assert_true (mesh_fs_remove (test->remove_before_revalidate, &error));
              g_assert_no_error (error);
              test->remove_before_revalidate = NULL;
            }
          soup_server_message_set_status (message, SOUP_STATUS_NOT_MODIFIED, NULL);
          return;
        }
    }

  guint status = SOUP_STATUS_OK;
  const gchar *body = "hello";
  g_autofree gchar *large = NULL;
  if (g_str_equal (path, "/large") || g_str_equal (path, "/missing-page"))
    {
      large = g_strnfill (8 * 1024, 'a');
      body = large;
      if (g_str_equal (path, "/missing-page"))
        status = SOUP_STATUS_NOT_FOUND;
    }
  else if (g_str_equal (path, "/mirror") && test->secondary)
    body = "secondary";
  else if (g_str_equal (path, "/hash"))
    body = test->secondary ? "good" : "bad";
  else if (!g_str_equal (path, "/hello") && !g_str_equal (path, "/cache"))
    {
      status = SOUP_STATUS_NOT_FOUND;
      body = "missing";
    }
  soup_server_message_set_status (message, status, NULL);
  soup_server_message_set_response (message, "text/plain", SOUP_MEMORY_COPY, body, strlen (body));
}

static gboolean
server_open (TestServer *test, gboolean secondary)
{
  g_autoptr (GError) error = NULL;
  test->secondary = secondary;
  test->server = soup_server_new (NULL, NULL);
  soup_server_add_handler (test->server, NULL, server_handler, test, NULL);
  if (!soup_server_listen_local (test->server, 0, SOUP_SERVER_LISTEN_IPV4_ONLY, &error))
    {
      g_test_skip (error->message);
      return FALSE;
    }
  GSList *addresses = soup_server_get_uris (test->server);
  test->base = g_uri_to_string (addresses->data);
  g_slist_free_full (addresses, (GDestroyNotify) g_uri_unref);
  return TRUE;
}

static void
server_clear (TestServer *test)
{
  if (test->paused)
    {
      soup_server_message_set_status (test->paused, SOUP_STATUS_OK, NULL);
      soup_server_message_unpause (test->paused);
      g_clear_object (&test->paused);
    }
  if (test->server)
    soup_server_disconnect (test->server);
  g_clear_object (&test->server);
  g_free (test->base);
}

G_DEFINE_AUTO_CLEANUP_CLEAR_FUNC (TestServer, server_clear)

typedef struct
{
  GMainLoop *loop;
  MeshNetResponse *response;
  GError *error;
} Request;

static void
request_done (GObject *source, GAsyncResult *async, gpointer data)
{
  Request *request = data;
  request->response = mesh_net_action_run_finish (MESH_NET_ACTION (source), async, &request->error);
  g_main_loop_quit (request->loop);
}

static void
request_deadline (gpointer data)
{
  (void) data;
  g_error ("Local HTTP test did not complete");
}

static MeshNetResponse *
download (SoupSession *session, const MeshDownloadOptions *options, GCancellable *cancellable, GError **error)
{
  g_autoptr (GMainLoop) loop = g_main_loop_new (NULL, FALSE);
  g_autoptr (MeshNetAction) action = mesh_download_new (session, options);
  Request request = { .loop = loop };
  const guint deadline = g_timeout_add_seconds_once (10, request_deadline, NULL);
  mesh_net_action_run_async (action, cancellable, NULL, NULL, request_done, &request);
  g_main_loop_run (loop);
  g_source_remove (deadline);
  if (request.error)
    g_propagate_error (error, request.error);
  return request.response;
}

static void
http_basic (void)
{
  g_auto (TestServer) server = { 0 };
  if (!server_open (&server, FALSE))
    return;
  g_autoptr (SoupSession) session = soup_session_new ();
  g_autoptr (GError) error = NULL;
  g_autofree gchar *uri = g_strconcat (server.base, "redirect", NULL);
  MeshDownloadOptions options = { .uri = uri };
  g_autoptr (MeshNetResponse) response = download (session, &options, NULL, &error);
  g_assert_no_error (error);
  assert_bytes (response->body, "hello");
  g_assert_cmpuint (response->http_status, ==, 200);
  g_assert_true (g_str_has_suffix (response->uri, "/hello"));

  g_autofree gchar *not_found = g_strconcat (server.base, "missing-page", NULL);
  options.uri = not_found;
  options.validation.has_maximum_size = TRUE;
  options.validation.maximum_size = 5;
  g_autoptr (MeshNetResponse) missed = download (session, &options, NULL, &error);
  g_assert_null (missed);
  g_assert_error (error, G_IO_ERROR, G_IO_ERROR_NOT_FOUND);
  g_clear_error (&error);

  g_autofree gchar *large = g_strconcat (server.base, "large", NULL);
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-net-test-XXXXXX", &error);
  g_assert_no_error (error);
  g_autofree gchar *destination = g_build_filename (root, "download", NULL);
  options.uri = large;
  options.destination = destination;
  g_autoptr (MeshNetResponse) rejected = download (session, &options, NULL, &error);
  g_assert_null (rejected);
  g_assert_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA);
  g_clear_error (&error);
  g_assert_false (g_file_test (destination, G_FILE_TEST_EXISTS));
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

static void
http_fallback (void)
{
  g_auto (TestServer) primary = { 0 };
  g_auto (TestServer) secondary = { 0 };
  if (!server_open (&primary, FALSE) || !server_open (&secondary, TRUE))
    return;
  g_autoptr (SoupSession) session = soup_session_new ();
  g_autoptr (MeshMirrors) list = mesh_mirrors_new ();
  const gchar *site[] = { primary.base, secondary.base, NULL };
  const gchar *const *sites[] = { site, NULL };
  mesh_mirrors_set_sites (list, sites);
  g_autoptr (GError) error = NULL;

  g_autofree gchar *not_there = g_strconcat (primary.base, "mirror", NULL);
  MeshDownloadOptions options = { .uri = not_there, .mirrors = list };
  g_autoptr (MeshNetResponse) mirrored = download (session, &options, NULL, &error);
  g_assert_no_error (error);
  assert_bytes (mirrored->body, "secondary");
  g_assert_true (g_str_has_prefix (mirrored->uri, secondary.base));
  g_assert_cmpuint (primary.requests, ==, 1);

  g_autofree gchar *hash = g_compute_checksum_for_string (G_CHECKSUM_SHA256, "good", -1);
  g_autofree gchar *hash_path = g_strconcat (primary.base, "hash", NULL);
  options.uri = hash_path;
  options.validation.algorithm = G_CHECKSUM_SHA256;
  options.validation.expected_digest = hash;
  g_autoptr (MeshNetResponse) validated = download (session, &options, NULL, &error);
  g_assert_no_error (error);
  assert_bytes (validated->body, "good");
}

static void
http_deadlines (void)
{
  g_auto (TestServer) server = { 0 };
  if (!server_open (&server, FALSE))
    return;
  g_autoptr (SoupSession) session = soup_session_new ();
  g_autoptr (GError) error = NULL;
  g_autofree gchar *url = g_strconcat (server.base, "stall", NULL);
  const MeshDownloadOptions options = { .uri = url, .stall_timeout_ms = 250 };
  g_autoptr (MeshNetResponse) stalled = download (session, &options, NULL, &error);
  g_assert_null (stalled);
  g_assert_error (error, G_IO_ERROR, G_IO_ERROR_TIMED_OUT);
  g_clear_error (&error);

  g_autoptr (GCancellable) cancellable = g_cancellable_new ();
  g_cancellable_cancel (cancellable);
  g_autoptr (MeshNetResponse) cancelled = download (session, &options, cancellable, &error);
  g_assert_null (cancelled);
  g_assert_error (error, G_IO_ERROR, G_IO_ERROR_CANCELLED);
}

static void
http_revalidate (void)
{
  g_auto (TestServer) server = { 0 };
  if (!server_open (&server, FALSE))
    return;
  g_autoptr (SoupSession) session = soup_session_new ();
  g_autoptr (MeshHttpCache) cache = mesh_http_cache_new (NULL);
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-http-revalidate-XXXXXX", &error);
  g_assert_no_error (error);
  mesh_http_cache_add_base (cache, "base", root);
  g_autoptr (MeshCacheEntry) entry = mesh_http_cache_resolve (cache, "base", "cache", NULL);
  g_autofree gchar *url = g_strconcat (server.base, "cache", NULL);
  const MeshDownloadOptions options = { .uri = url, .cache = cache, .entry = entry };

  g_autoptr (MeshNetResponse) downloaded = download (session, &options, NULL, &error);
  g_assert_no_error (error);
  g_assert_cmpuint (downloaded->http_status, ==, 200);
  g_assert_false (downloaded->used_local_file);
  g_assert_false (mesh_cache_entry_is_stale (entry));

  g_autoptr (MeshNetResponse) cached = download (session, &options, NULL, &error);
  g_assert_no_error (error);
  g_assert_true (cached->used_local_file);
  g_assert_cmpuint (server.requests, ==, 1);

  mesh_cache_entry_set_stale (entry, TRUE);
  g_autoptr (MeshNetResponse) revalidated = download (session, &options, NULL, &error);
  g_assert_no_error (error);
  g_assert_cmpuint (revalidated->http_status, ==, 304);
  g_assert_true (revalidated->used_local_file);
  g_assert_cmpuint (server.requests, ==, 2);

  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

typedef struct
{
  GMainLoop *loop;
  GBytes *body;
  GError *error;
} PostResult;

static void
http_revalidate_missing_body (void)
{
  g_auto (TestServer) server = { 0 };
  if (!server_open (&server, FALSE))
    return;
  g_autoptr (SoupSession) session = soup_session_new ();
  g_autoptr (MeshHttpCache) cache = mesh_http_cache_new (NULL);
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-http-revalidate-removed-XXXXXX", &error);
  g_assert_no_error (error);
  mesh_http_cache_add_base (cache, "base", root);
  g_autoptr (MeshCacheEntry) entry = mesh_http_cache_resolve (cache, "base", "cache", NULL);
  g_autofree gchar *url = g_strconcat (server.base, "cache", NULL);
  const MeshDownloadOptions options = { .uri = url, .cache = cache, .entry = entry };
  g_autoptr (MeshNetResponse) original = download (session, &options, NULL, &error);
  g_assert_no_error (error);
  g_assert_nonnull (original);

  mesh_cache_entry_set_stale (entry, TRUE);
  server.remove_before_revalidate = mesh_cache_entry_path (entry);
  g_autoptr (MeshNetResponse) recovered = download (session, &options, NULL, &error);
  g_assert_no_error (error);
  g_assert_nonnull (recovered);
  g_assert_cmpuint (recovered->http_status, ==, SOUP_STATUS_OK);
  g_assert_false (recovered->used_local_file);
  g_assert_cmpuint (server.requests, ==, 3);
  g_assert_false (mesh_cache_entry_is_stale (entry));
  g_autoptr (GBytes) contents = mesh_fs_read (mesh_cache_entry_path (entry), &error);
  g_assert_no_error (error);
  assert_bytes (contents, "hello");
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

typedef enum
{
  REJECT_DIGEST,
  REJECT_SIZE,
  REJECT_SCHEMA
} Rejection;

static gboolean
reject_schema (GBytes *bytes, gpointer data, GError **error)
{
  (void) data;
  assert_bytes (bytes, "hello");
  g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "Expected JSON metadata");
  return FALSE;
}

static void
http_reject_preserves_destination (gconstpointer data)
{
  const Rejection reason = GPOINTER_TO_INT (data);
  g_auto (TestServer) server = { 0 };
  if (!server_open (&server, FALSE))
    return;
  g_autoptr (SoupSession) session = soup_session_new ();
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-http-reject-XXXXXX", &error);
  g_assert_no_error (error);
  g_autofree gchar *path = g_build_filename (root, "installed", NULL);
  g_assert_true (g_file_set_contents (path, "installed copy", -1, &error));
  g_autofree gchar *url = g_strconcat (server.base, "hello", NULL);
  g_autofree gchar *digest = g_compute_checksum_for_string (G_CHECKSUM_SHA256, "expected", -1);
  MeshDownloadOptions options = { .uri = url, .destination = path };
  if (reason == REJECT_DIGEST)
    {
      options.validation.algorithm = G_CHECKSUM_SHA256;
      options.validation.expected_digest = digest;
    }
  else if (reason == REJECT_SIZE)
    options.validation = (MeshNetValidation){ .has_maximum_size = TRUE, .maximum_size = 6, .require_exact_size = TRUE };
  else
    {
      options.validation = (MeshNetValidation){ .has_maximum_size = TRUE, .maximum_size = 16 };
      options.validate_body = reject_schema;
    }

  g_autoptr (MeshNetResponse) response = download (session, &options, NULL, &error);
  g_assert_null (response);
  g_assert_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA);
  g_clear_error (&error);
  g_autoptr (GBytes) contents = mesh_fs_read (path, &error);
  g_assert_no_error (error);
  assert_bytes (contents, "installed copy");
  g_autoptr (GDir) directory = g_dir_open (root, 0, &error);
  g_assert_no_error (error);
  g_assert_cmpstr (g_dir_read_name (directory), ==, "installed");
  g_assert_null (g_dir_read_name (directory));
  g_clear_pointer (&directory, g_dir_close);
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

static void
post_finished (GObject *source, GAsyncResult *result, gpointer data)
{
  PostResult *post = data;
  post->body = mesh_json_post_finish (SOUP_SESSION (source), result, &post->error);
  g_main_loop_quit (post->loop);
}

static void
http_post (void)
{
  g_auto (TestServer) server = { 0 };
  if (!server_open (&server, FALSE))
    return;
  g_autoptr (SoupSession) session = soup_session_new ();
  g_autoptr (GMainLoop) loop = g_main_loop_new (NULL, FALSE);
  g_autofree gchar *url = g_strconcat (server.base, "post", NULL);
  const MeshJsonPostOptions options = { .uri = url, .curseforge_key = "test-key", .paste_token = "test-token" };
  g_autoptr (GBytes) request = g_bytes_new_static ("{}", 2);
  PostResult response = { .loop = loop };
  const guint timeout = g_timeout_add_seconds_once (10, request_deadline, NULL);
  mesh_json_post_async (session, &options, request, NULL, NULL, NULL, post_finished, &response);
  g_main_loop_run (loop);
  g_source_remove (timeout);
  g_assert_no_error (response.error);
  assert_bytes (response.body, "{\"ok\":true}");
  g_bytes_unref (response.body);
}
#endif

gint
main (gint argc, gchar **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add_func ("/net/mirrors", mirrors);
  g_test_add_func ("/net/atomic-file-sink", file_sink);
  g_test_add_func ("/net/http-cache", http_cache);
  g_test_add_func ("/net/legacy-http-cache", legacy_http_cache);
  g_test_add_data_func ("/net/cache/mtime-only", NULL, cache_payload_changes);
  g_test_add_data_func ("/net/cache/modified-payload", GINT_TO_POINTER (TRUE), cache_payload_changes);
  g_test_add_func ("/net/cache/eviction-persists", cache_evicts_payload_metadata);
  g_test_add_func ("/net/cache/rebuild-invalid-index", cache_recovers_after_bad_index);
  g_test_add_func ("/net/batch", batch);
#ifdef MESH_TEST_HTTP
  g_test_add_func ("/net/http/basic", http_basic);
  g_test_add_func ("/net/http/fallback", http_fallback);
  g_test_add_func ("/net/http/cancellation", http_deadlines);
  g_test_add_func ("/net/http/revalidate", http_revalidate);
  g_test_add_func ("/net/http/revalidate-missing-body", http_revalidate_missing_body);
  g_test_add_data_func ("/net/http/reject-digest-atomically", GINT_TO_POINTER (REJECT_DIGEST), http_reject_preserves_destination);
  g_test_add_data_func ("/net/http/reject-size-atomically", GINT_TO_POINTER (REJECT_SIZE), http_reject_preserves_destination);
  g_test_add_data_func ("/net/http/reject-schema-atomically", GINT_TO_POINTER (REJECT_SCHEMA), http_reject_preserves_destination);
  g_test_add_func ("/net/http/post", http_post);
#endif
  return g_test_run ();
}
