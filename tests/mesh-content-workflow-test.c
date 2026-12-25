#include "mesh-content-list-export.h"
#include "mesh-file-system.h"
#include "mesh-json.h"
#include "mesh-mod-update-check-task.h"
#include "mesh-modrinth-content-model.h"
#include "mesh-pack-layout.h"
#include "mesh-zip.h"

#ifdef MESH_MODPLATFORM_HTTP
#include <libsoup/soup.h>
#endif

typedef struct
{
  const gchar *first;
  const gchar *second;
  gboolean shaders;
  gboolean datapack;
} PackLayout;

static void
pack_layout (gconstpointer data)
{
  const PackLayout *fixture = data;
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-pack-layout-XXXXXX", &error);
  g_assert_no_error (error);
  g_autofree gchar *folder = g_build_filename (root, "unpacked", NULL);
  g_autofree gchar *zip = g_build_filename (root, "pack.zip", NULL);
  g_autoptr (GBytes) payload = g_bytes_new_static ("fixture", 7);
  MeshZipEntry entries[] = {
    { .name = fixture->first, .contents = payload },
    { .name = fixture->second, .contents = payload },
  };
  guint count = fixture->second ? 2 : 1;
  for (guint i = 0; i < count; i++)
    {
      g_autofree gchar *file = g_build_filename (folder, entries[i].name, NULL);
      g_assert_true (mesh_fs_write (file, payload, &error));
      g_assert_no_error (error);
    }
  g_assert_true (mesh_zip_write (zip, entries, count, NULL, NULL, NULL, &error));
  g_assert_no_error (error);
  g_assert_cmpint (mesh_pack_layout_is_shader (zip), ==, fixture->shaders);
  g_assert_cmpint (mesh_pack_layout_is_datapack (zip), ==, fixture->datapack);
  g_assert_cmpint (mesh_pack_layout_is_shader (folder), ==, fixture->shaders);
  g_assert_cmpint (mesh_pack_layout_is_datapack (folder), ==, fixture->datapack);
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

static void
list_export_formats (void)
{
  const gchar *const authors[] = { "Alice", "Bob", NULL };
  MeshContentListItem first = { .name = "A, \"quoted\"_[mod]", .version = "2.0", .url = "https://example.test/page?a=1&b=2", .filename = "fixture.jar", .mod_id = "fixture", .authors = authors };
  MeshContentListItem second = { .name = "Bare" };
  g_autoptr (GPtrArray) list = g_ptr_array_new ();
  g_ptr_array_add (list, &first);
  g_ptr_array_add (list, &second);
  const MeshListFields all = MESH_LIST_AUTHORS | MESH_LIST_URL | MESH_LIST_VERSION | MESH_LIST_FILENAME;
  g_autofree gchar *csv = mesh_content_list_render (list, MESH_LIST_CSV, all);
  g_assert_cmpstr (csv, ==, "\"A, \"\"quoted\"\"_[mod]\",https://example.test/page?a=1&b=2,2.0,\"Alice,Bob\",fixture.jar\nBare,,,,");
  g_autofree gchar *html = mesh_content_list_render (list, MESH_LIST_HTML, all);
  g_assert_nonnull (strstr (html, "<a href=\"https://example.test/page?a=1&amp;b=2\">A, &quot;quoted&quot;_[mod]</a>"));
  g_assert_nonnull (strstr (html, "by Alice, Bob (fixture.jar)"));
  g_autofree gchar *markdown = mesh_content_list_render (list, MESH_LIST_MARKDOWN, all);
  g_assert_nonnull (strstr (markdown, "\\_\\[mod\\]](https://example.test/page?a=1&b=2)"));
  g_autofree gchar *text = mesh_content_list_render (list, MESH_LIST_TEXT, MESH_LIST_URL);
  g_assert_cmpstr (text, ==, "A, \"quoted\"_[mod] (https://example.test/page?a=1&b=2)\nBare");

  g_autofree gchar *json = mesh_content_list_render (list, MESH_LIST_JSON, all);
  g_autoptr (GBytes) bytes = g_bytes_new_static (json, strlen (json));
  g_autoptr (GError) error = NULL;
  g_autoptr (JsonNode) root = mesh_json_parse (bytes, TRUE, &error);
  g_assert_no_error (error);
  JsonArray *records = json_node_get_array (root);
  g_assert_cmpuint (json_array_get_length (records), ==, 2);
  JsonObject *full = json_array_get_object_element (records, 0);
  g_assert_cmpstr (json_object_get_string_member (full, "name"), ==, first.name);
  g_assert_cmpstr (json_object_get_string_member (full, "version"), ==, first.version);
  g_assert_cmpstr (json_object_get_string_member (full, "url"), ==, first.url);
  g_assert_cmpstr (json_object_get_string_member (full, "filename"), ==, first.filename);
  JsonArray *parsed_authors = json_object_get_array_member (full, "authors");
  g_assert_cmpuint (json_array_get_length (parsed_authors), ==, 2);
  g_assert_cmpstr (json_array_get_string_element (parsed_authors, 1), ==, "Bob");
  JsonObject *bare = json_array_get_object_element (records, 1);
  g_assert_false (json_object_has_member (bare, "authors"));
  g_assert_false (json_object_has_member (bare, "url"));
  g_assert_cmpstr (json_object_get_string_member (bare, "filename"), ==, "");
  g_autofree gchar *custom = mesh_content_list_render_template (list, "{name}|{mod_id}|{url}|{version}|{authors}|{filename}|{unknown}");
  g_assert_cmpstr (custom, ==, "A, \"quoted\"_[mod]|fixture|https://example.test/page?a=1&b=2|2.0|Alice, Bob|fixture.jar|{unknown}\nBare||||||{unknown}");
  g_assert_cmpstr (mesh_content_list_extension (MESH_LIST_CUSTOM), ==, ".txt");
}

#ifdef MESH_MODPLATFORM_HTTP
typedef struct
{
  MeshModUpdateCheck *check;
  guint requests;
  gboolean abort_request;
} UpdateFixture;

static void
update_reply (SoupServer *server, SoupServerMessage *message, const gchar *path, GHashTable *query, gpointer data)
{
  (void) server;
  UpdateFixture *fixture = data;
  fixture->requests++;
  g_assert_nonnull (query);
  g_assert_cmpstr (g_hash_table_lookup (query, "game_versions"), ==, "[\"1.21.1\"]");
  g_assert_cmpstr (g_hash_table_lookup (query, "loaders"), ==, "[\"fabric\"]");
  const gchar *body;
  if (g_str_equal (path, "/v2/project/bad/version"))
    body = "{}";
  else if (g_str_equal (path, "/v2/project/same/version"))
    body = "[{\"id\":\"second\",\"loaders\":[\"fabric\"],\"files\":[{\"filename\":\"same-new.jar\","
           "\"url\":\"https://example.test/same-new.jar\",\"hashes\":{\"sha1\":\"d3486ae9136e7856bc42212385ea797094475802\"}}]}]";
  else if (g_str_equal (path, "/v2/project/changed/version"))
    body = "[{\"id\":\"new\",\"loaders\":[\"fabric\"],\"files\":[{\"filename\":\"new.jar\","
           "\"url\":\"https://example.test/new.jar\"}]}]";
  else
    g_error ("Unexpected update request: %s", path);
  if (fixture->abort_request)
    g_assert_true (mesh_task_abort (MESH_TASK (fixture->check)));
  soup_server_message_set_status (message, SOUP_STATUS_OK, NULL);
  soup_server_message_set_response (message, "application/json", SOUP_MEMORY_STATIC, body, strlen (body));
}

static void
route_update (SoupSession *session, SoupMessage *message, gpointer data)
{
  (void) session;
  GUri *original = soup_message_get_uri (message);
  GUri *base = data;
  g_assert_cmpstr (g_uri_get_host (original), ==, "api.modrinth.com");
  g_autoptr (GUri) local = g_uri_build (G_URI_FLAGS_ENCODED, "http", NULL, g_uri_get_host (base), g_uri_get_port (base),
                                        g_uri_get_path (original), g_uri_get_query (original), NULL);
  soup_message_set_uri (message, local);
}

static void
update_finished (MeshTask *task, gboolean *done)
{
  (void) task;
  *done = TRUE;
}

static void
mod_update_check (gconstpointer data)
{
  g_autoptr (GError) error = NULL;
  g_autoptr (SoupServer) server = soup_server_new (NULL, NULL);
  if (!soup_server_listen_local (server, 0, SOUP_SERVER_LISTEN_IPV4_ONLY, &error))
    {
      g_test_skip (error->message);
      return;
    }
  gboolean abort_request = GPOINTER_TO_INT (data);
  UpdateFixture fixture = { .abort_request = abort_request };
  soup_server_add_handler (server, NULL, update_reply, &fixture, NULL);
  GSList *uris = soup_server_get_uris (server);
  g_autoptr (GUri) local = g_uri_ref (uris->data);
  g_slist_free_full (uris, (GDestroyNotify) g_uri_unref);
  g_autoptr (SoupSession) session = soup_session_new ();
  g_signal_connect (session, "request-queued", G_CALLBACK (route_update), local);
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-mod-update-XXXXXX", &error);
  g_assert_no_error (error);
  g_autoptr (MeshModMetadataIndex) index = mesh_mod_metadata_index_new (root);
  const MeshModOrigin origins[] = {
    { .filename = "old.jar", .platform = "modrinth", .project_id = "changed", .name = "Changed", .version_id = "old", .dependency = TRUE },
    { .filename = "same.jar", .platform = "modrinth", .project_id = "same", .name = "Same", .version_id = "first", .sha1 = "d3486ae9136e7856bc42212385ea797094475802" },
    { .filename = "bad.jar", .platform = "modrinth", .project_id = "bad", .name = "Bad", .version_id = "1" },
  };
  for (guint i = 0; i < G_N_ELEMENTS (origins); i++)
    {
      g_autofree gchar *path = g_build_filename (root, origins[i].filename, NULL);
      g_assert_true (g_file_set_contents (path, "fixture", -1, &error));
      g_assert_no_error (error);
      g_assert_true (mesh_mod_metadata_index_put (index, &origins[i], &error));
      g_assert_no_error (error);
    }
  g_autoptr (MeshModUpdateCheck) check = mesh_mod_update_check_new (session, index, MESH_CONTENT_MOD, "1.21.1", "fabric");
  fixture.check = check;
  gboolean done = FALSE;
  g_signal_connect (check, "finished", G_CALLBACK (update_finished), &done);
  g_assert_true (mesh_task_start (MESH_TASK (check)));
  gint64 deadline = g_get_monotonic_time () + 5 * G_TIME_SPAN_SECOND;
  while (!done && g_get_monotonic_time () < deadline)
    {
      while (g_main_context_iteration (NULL, FALSE))
        ;
      g_usleep (10000);
    }
  g_assert_true (done);
  const GPtrArray *results = mesh_mod_update_check_results (check);
  if (abort_request)
    {
      g_assert_cmpint (mesh_task_state (MESH_TASK (check)), ==, MESH_TASK_ABORTED);
      g_assert_cmpuint (results->len, ==, 0);
      g_assert_cmpuint (fixture.requests, ==, 1);
    }
  else
    {
      g_assert_cmpint (mesh_task_state (MESH_TASK (check)), ==, MESH_TASK_SUCCEEDED);
      g_assert_cmpuint (fixture.requests, ==, G_N_ELEMENTS (origins));
      g_assert_cmpuint (results->len, ==, 1);
      const MeshDownloadItem *item = results->pdata[0];
      g_assert_true (item->replace_existing);
      g_assert_cmpstr (item->replaces_filename, ==, "old.jar");
      g_assert_cmpstr (item->origin->filename, ==, "new.jar");
      g_assert_cmpstr (item->origin->version_id, ==, "new");
      g_assert_true (item->origin->dependency);
      g_auto (GStrv) warnings = mesh_task_warnings (MESH_TASK (check));
      g_assert_nonnull (warnings);
      g_assert_cmpuint (g_strv_length (warnings), ==, 1);
    }
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}
#endif

static void
modrinth_description_rendering (void)
{
  const gchar *markdown =
      "Sodium is a powerful optimization mod for the Minecraft client.\n"
      "\n"
      "<center> <img src=\"https://cdn.modrinth.com/data/AANobbMI/images/5ca2e8f6c72f3d543dd3dc95b706964c5678d80e.png\" alt=\"Sodium 0.4 Comparison\"></img> <p> spacing </p> </center>\n"
      "\n"
      "<h1 id=\"installation\">📥 Installation Guide</h1>\n"
      "If you would like to **support** development, consider `buying a coffee`.\n"
      "\n"
      "```\n"
      "Place Sodium into your mods folder like anything else.\n"
      "```\n"
      "\n"
      "The mod *optimizes* rendering ~~drastically~~: see <https://modrinth.com/mod/sodium>.\n"
      "Count 1 < 2 or a & b.\n";
  g_autofree gchar *html = mesh_modrinth_render_description (markdown);
  g_assert_nonnull (html);
  g_assert_nonnull (strstr (html, "<img src=\"https://cdn.modrinth.com/data/AANobbMI/images/5ca2e8f6c72f3d543dd3dc95b706964c5678d80e.png\""));
  g_assert_nonnull (strstr (html, "<h1 id=\"installation\">📥 Installation Guide</h1>"));
  g_assert_null (strstr (html, "&lt;img"));
  g_assert_null (strstr (html, "&lt;center&gt;"));
  g_assert_nonnull (strstr (html, "<strong>support</strong>"));
  g_assert_nonnull (strstr (html, "<code>buying a coffee</code>"));
  g_assert_nonnull (strstr (html, "<em>optimizes</em>"));
  g_assert_nonnull (strstr (html, "<del>drastically</del>"));
  g_assert_nonnull (strstr (html, "<pre><code>Place Sodium into your mods folder"));
  g_assert_nonnull (strstr (html, "href=\"https://modrinth.com/mod/sodium\""));
  g_assert_nonnull (strstr (html, "1 &lt; 2 or a &amp; b"));
  g_assert_null (strstr (html, "1 < 2"));
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  static const PackLayout shader = { "shaders/program.fsh", NULL, TRUE, FALSE };
  static const PackLayout nested_shader = { "Preset/shaders/program.fsh", "README.txt", TRUE, FALSE };
  static const PackLayout datapack = { "pack.mcmeta", "data/demo/functions/init.mcfunction", FALSE, TRUE };
  static const PackLayout nested_datapack = { "Pack/pack.mcmeta", "Pack/data/demo/functions/init.mcfunction", FALSE, TRUE };
  static const PackLayout mismatched_roots = { "First/pack.mcmeta", "Second/data/demo/init.mcfunction", FALSE, FALSE };
  static const PackLayout resources = { "pack.mcmeta", "assets/minecraft/lang/en_us.json", FALSE, FALSE };
  g_test_add_data_func ("/content-layout/shaders", &shader, pack_layout);
  g_test_add_data_func ("/content-layout/nested-shaders", &nested_shader, pack_layout);
  g_test_add_data_func ("/content-layout/datapack", &datapack, pack_layout);
  g_test_add_data_func ("/content-layout/nested-datapack", &nested_datapack, pack_layout);
  g_test_add_data_func ("/content-layout/mismatched-roots", &mismatched_roots, pack_layout);
  g_test_add_data_func ("/content-layout/resource-pack", &resources, pack_layout);
  g_test_add_func ("/content-list/export-formats", list_export_formats);
  g_test_add_func ("/content-modrinth/description-rendering", modrinth_description_rendering);
#ifdef MESH_MODPLATFORM_HTTP
  g_test_add_data_func ("/content-update/check", NULL, mod_update_check);
  g_test_add_data_func ("/content-update/abort", GINT_TO_POINTER (TRUE), mod_update_check);
#endif
  return g_test_run ();
}
