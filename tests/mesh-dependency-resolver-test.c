#include <libsoup/soup.h>

#include "mesh-dependency-resolver.h"
#include "mesh-file-system.h"

#define FILES(name) ",\"files\":[{\"filename\":\"" name ".jar\",\"url\":\"https://example.test/" name ".jar\"}]"
#define REQUIRED(project) "{\"project_id\":\"" project "\",\"dependency_type\":\"required\"}"

static const struct
{
  const gchar *path;
  const gchar *json;
} responses[] = {
  { "/v2/version/root-a",
    "{\"dependencies\":[{\"project_id\":\"shared\",\"dependency_type\":\"optional\"},"
    "{\"project_id\":\"installed\",\"version_id\":\"existing\",\"dependency_type\":\"required\"},"
    "{\"project_id\":\"ignored\",\"dependency_type\":\"incompatible\"},"
    "{\"version_id\":\"optional-v\",\"dependency_type\":\"optional\"},null]}" },
  { "/v2/version/root-b", "{\"dependencies\":[" REQUIRED ("shared") "," REQUIRED ("missing") "," REQUIRED ("alternate") "]}" },
  { "/v2/project/shared/version",
    "[{\"id\":\"fabric-old\",\"loaders\":[\"fabric\"],\"date_published\":\"2026-08-01T00:00:00Z\"" FILES ("old") "},"
                                                                                                                 "{\"id\":\"forge-new\",\"loaders\":[\"forge\"],\"date_published\":\"2026-12-01T00:00:00Z\"" FILES ("forge") "},"
                                                                                                                                                                                                                             "{\"id\":\"fabric-new\",\"loaders\":[\"fabric\"],\"date_published\":\"2026-09-01T00:00:00Z\","
                                                                                                                                                                                                                             "\"dependencies\":[" REQUIRED ("leaf") "," REQUIRED ("root-a") "]" FILES ("shared") "}]" },
  { "/v2/project/shared", "{\"id\":\"shared\",\"title\":\"Shared Runtime\"}" },
  { "/v2/project/leaf/version", "[{\"id\":\"leaf-v\"" FILES ("leaf") "}]" },
  { "/v2/project/leaf", "{\"id\":\"leaf\",\"title\":\"Leaf Runtime\"}" },
  { "/v2/version/optional-v", "{\"id\":\"optional-v\",\"project_id\":\"optional\"" FILES ("optional") "}" },
  { "/v2/project/optional", "{\"id\":\"optional\",\"title\":\"Optional Runtime\"}" },
  { "/v2/project/missing/version", "[]" },
  { "/v2/project/alternate/version", "[]" },
  { "/v2/project/alternate", "{\"id\":\"alternate\",\"title\":\"Alternate Runtime\",\"slug\":\"alternate-runtime\"}" },
  { "/v1/mods/search", "{\"data\":[null,{\"id\":300,\"name\":\"Unrelated\",\"slug\":\"other\"},"
                       "{\"id\":301,\"name\":\"Alternate Runtime CF\",\"slug\":\"alternate-runtime\"}]}" },
  { "/v1/mods/301/files", "{\"data\":[{\"id\":302,\"fileName\":\"alternate.jar\",\"gameVersions\":[\"1.21.1\",\"Fabric\"]}]}" },
  { "/v1/mods/42/files/43", "{\"data\":{\"dependencies\":[{\"modId\":44,\"relationType\":3},{\"modId\":45,\"relationType\":5}]}}" },
  { "/v1/mods/44/files", "{\"data\":[{\"id\":46,\"fileName\":\"curse.jar\",\"downloadUrl\":\"https://example.test/curse.jar\","
                         "\"gameVersions\":[\"1.21.1\",\"Fabric\"]}]}" },
  { "/v1/mods/44", "{\"data\":{\"id\":44,\"name\":\"Curse Runtime\"}}" },
};

static void
reply (SoupServer *server, SoupServerMessage *message, const gchar *path, GHashTable *query, gpointer data)
{
  (void) server;
  (void) data;
  g_assert_cmpstr (soup_server_message_get_method (message), ==, "GET");
  for (guint i = 0; i < G_N_ELEMENTS (responses); ++i)
    if (g_str_equal (path, responses[i].path))
      {
        if (g_str_has_suffix (path, "/version"))
          {
            g_assert_nonnull (query);
            g_assert_cmpstr (g_hash_table_lookup (query, "game_versions"), ==, "[\"1.21.1\"]");
            g_assert_cmpstr (g_hash_table_lookup (query, "loaders"), ==, "[\"fabric\"]");
          }
        if (g_str_has_suffix (path, "/files"))
          {
            g_assert_nonnull (query);
            g_assert_cmpstr (g_hash_table_lookup (query, "gameVersion"), ==, "1.21.1");
            g_assert_cmpstr (g_hash_table_lookup (query, "modLoaderType"), ==, "4");
          }
        soup_server_message_set_status (message, SOUP_STATUS_OK, NULL);
        soup_server_message_set_response (message, "application/json", SOUP_MEMORY_STATIC,
                                          responses[i].json, strlen (responses[i].json));
        return;
      }
  g_assert_cmpstr (path, ==, "/v2/project/missing");
  soup_server_message_set_status (message, SOUP_STATUS_NOT_FOUND, NULL);
}

static gboolean
route_request (GSignalInvocationHint *hint, guint length, const GValue *values, gpointer data)
{
  (void) hint;
  g_assert_cmpuint (length, ==, 2);
  SoupMessage *message = g_value_get_object (&values[1]);
  GUri *uri = soup_message_get_uri (message);
  g_assert_nonnull (uri);
  const gchar *host = g_uri_get_host (uri);
  g_assert_true (g_strcmp0 (host, "api.modrinth.com") == 0 || g_strcmp0 (host, "api.curseforge.com") == 0);
  GUri *server = data;
  g_autoptr (GUri) local = g_uri_build (G_URI_FLAGS_ENCODED, "http", NULL, g_uri_get_host (server),
                                        g_uri_get_port (server), g_uri_get_path (uri), g_uri_get_query (uri), NULL);
  soup_message_set_uri (message, local);
  return TRUE;
}

static void
finished (MeshTask *task, GMainLoop *loop)
{
  (void) task;
  g_main_loop_quit (loop);
}

static void
assert_dependency (const MeshResolvedDependency *row, const gchar *filename, const gchar *version, gboolean required, const gchar *first, const gchar *second)
{
  g_assert_cmpint (row->required, ==, required);
  g_assert_cmpuint (row->required_by->len, ==, second ? 2 : 1);
  g_assert_cmpstr (row->required_by->pdata[0], ==, first);
  if (second)
    g_assert_cmpstr (row->required_by->pdata[1], ==, second);
  if (!filename)
    {
      g_assert_null (row->download);
      return;
    }
  g_assert_nonnull (row->download);
  g_assert_true (row->download->origin->dependency);
  g_assert_cmpstr (row->download->origin->filename, ==, filename);
  g_assert_cmpstr (row->download->origin->version_id, ==, version);
}

static void
transitive_dependencies (void)
{
  g_autoptr (GError) error = NULL;
  g_autoptr (SoupServer) server = soup_server_new (NULL, NULL);
  if (!soup_server_listen_local (server, 0, SOUP_SERVER_LISTEN_IPV4_ONLY, &error))
    {
      g_test_skip (error->message);
      return;
    }
  soup_server_add_handler (server, NULL, reply, NULL, NULL);
  GSList *uris = soup_server_get_uris (server);
  g_autoptr (GUri) local = g_uri_ref (uris->data);
  g_slist_free_full (uris, (GDestroyNotify) g_uri_unref);
  g_autoptr (SoupSession) session = soup_session_new ();
  guint signal = g_signal_lookup ("request-queued", G_OBJECT_TYPE (session));
  g_assert_cmpuint (signal, !=, 0);
  /* The resolver opens a fresh session in its worker for each provider request. */
  gulong route = g_signal_add_emission_hook (signal, 0, route_request, local, NULL);
  g_assert_cmpuint (route, !=, 0);

  g_autofree gchar *root = g_dir_make_tmp ("meshmc-dependencies-XXXXXX", &error);
  g_assert_no_error (error);
  g_autofree gchar *installed_path = g_build_filename (root, "existing.jar", NULL);
  g_assert_true (g_file_set_contents (installed_path, "fixture", -1, &error));
  g_assert_no_error (error);
  g_autoptr (MeshModMetadataIndex) installed = mesh_mod_metadata_index_new (root);
  MeshModOrigin existing = { .platform = "modrinth", .project_id = "installed", .version_id = "existing", .filename = "existing.jar" };
  g_assert_true (mesh_mod_metadata_index_put (installed, &existing, &error));
  g_assert_no_error (error);

  MeshModOrigin first = { .platform = "modrinth", .project_id = "root-a", .version_id = "root-a", .name = "First Mod" };
  MeshModOrigin second = { .platform = "modrinth", .project_id = "root-b", .version_id = "root-b", .name = "Second Mod" };
  MeshModOrigin third = { .platform = "curseforge", .project_id = "42", .version_id = "43", .name = "Third Mod" };
  MeshDownloadItem items[] = { { .origin = &first }, { .origin = &second }, { .origin = &third } };
  g_autoptr (GPtrArray) selected = g_ptr_array_new ();
  for (guint i = 0; i < G_N_ELEMENTS (items); ++i)
    g_ptr_array_add (selected, &items[i]);
  g_autoptr (MeshDependencyResolver) resolver = mesh_dependency_resolver_new (selected, installed, "1.21.1", "fabric");
  g_autoptr (GMainLoop) loop = g_main_loop_new (NULL, FALSE);
  g_signal_connect (resolver, "finished", G_CALLBACK (finished), loop);
  g_assert_true (mesh_task_start (MESH_TASK (resolver)));
  g_main_loop_run (loop);
  g_signal_remove_emission_hook (signal, route);
  g_assert_cmpint (mesh_task_state (MESH_TASK (resolver)), ==, MESH_TASK_SUCCEEDED);

  const GPtrArray *rows = mesh_dependency_resolver_results (resolver);
  g_assert_nonnull (rows);
  g_assert_cmpuint (rows->len, ==, 6);
  assert_dependency (rows->pdata[0], "shared.jar", "fabric-new", TRUE, "First Mod", "Second Mod");
  assert_dependency (rows->pdata[1], "optional.jar", "optional-v", FALSE, "First Mod", NULL);
  assert_dependency (rows->pdata[2], NULL, NULL, TRUE, "Second Mod", NULL);
  assert_dependency (rows->pdata[3], "alternate.jar", "302", TRUE, "Second Mod", NULL);
  assert_dependency (rows->pdata[4], "curse.jar", "46", TRUE, "Third Mod", NULL);
  assert_dependency (rows->pdata[5], "leaf.jar", "leaf-v", TRUE, "First Mod", "Second Mod");
  const MeshResolvedDependency *missing = rows->pdata[2];
  const MeshResolvedDependency *alternate = rows->pdata[3];
  g_assert_cmpstr (missing->project_id, ==, "missing");
  g_assert_cmpstr (alternate->project_id, ==, "301");
  g_assert_cmpint (alternate->provider, ==, MESH_CONTENT_CURSEFORGE);
  g_assert_true (alternate->download->browser_download_only);
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

gint
main (gint argc, gchar **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add_func ("/dependency-resolver/transitive", transitive_dependencies);
  return g_test_run ();
}
