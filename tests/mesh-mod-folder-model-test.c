#include "mesh-file-system.h"
#include "mesh-flame-api.h"
#include "mesh-mod-folder-model.h"
#include "mesh-mod-install-conflict-analyzer.h"
#include "mesh-modrinth-api.h"
#include "mesh-modrinth-hash-lookup-request.h"
#include "mesh-packwiz-sidecar.h"
#include "mesh-version-picker.h"
#include "mesh-zip.h"

#ifdef MESH_TEST_HTTP
#include "mesh-content-download-task.h"
#include <libsoup/soup.h>
#endif

static void
put (const gchar *root, const gchar *relative, const gchar *contents)
{
  g_autofree gchar *path = g_build_filename (root, relative, NULL);
  g_autoptr (GBytes) bytes = g_bytes_new (contents, strlen (contents));
  g_autoptr (GError) error = NULL;
  g_assert_true (mesh_fs_write (path, bytes, &error));
  g_assert_no_error (error);
}

static void
copy_folder (void)
{
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-mod-folder-XXXXXX", &error);
  g_assert_no_error (error);
  g_autofree gchar *source = g_build_filename (root, "test_folder", NULL);
  put (source, "pack.mcmeta", "{}");
  put (source, "assets/data", "example");
  for (guint i = 0; i < 2; ++i)
    {
      g_autofree gchar *destination = g_build_filename (root, i == 0 ? "first" : "second", NULL);
      g_autofree gchar *input = i == 0 ? g_strdup (source) : g_strconcat (source, G_DIR_SEPARATOR_S, NULL);
      g_autoptr (MeshModFolder) folder = mesh_mod_folder_new (destination, MESH_MOD_FOLDER_MODS);
      g_assert_true (mesh_mod_folder_install (folder, input, &error));
      g_assert_no_error (error);
      g_autofree gchar *meta = g_build_filename (destination, "test_folder", "pack.mcmeta", NULL);
      g_autofree gchar *assets = g_build_filename (destination, "test_folder", "assets", "data", NULL);
      g_assert_true (g_file_test (meta, G_FILE_TEST_IS_REGULAR));
      g_assert_true (g_file_test (assets, G_FILE_TEST_IS_REGULAR));
    }
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

static void
mod_install_and_sidecars (void)
{
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-mod-metadata-XXXXXX", &error);
  g_assert_no_error (error);
  g_autofree gchar *source = g_build_filename (root, "mymod.jar", NULL);
  g_autofree gchar *target = g_build_filename (root, "mods", NULL);
  static const gchar fabric[] = "{\"schemaVersion\":1,\"id\":\"mod\",\"name\":\"Fabric example\",\"version\":\"2.1\",\"authors\":[{\"name\":\"Dev\"}]}";
  g_autoptr (GBytes) metadata = g_bytes_new_static (fabric, sizeof fabric - 1);
  const MeshZipEntry input = { .name = "fabric.mod.json", .contents = metadata };
  g_assert_true (mesh_zip_write (source, &input, 1, NULL, NULL, NULL, &error));
  g_assert_no_error (error);
  g_autoptr (MeshModFolder) folder = mesh_mod_folder_new (target, MESH_MOD_FOLDER_MODS);
  g_assert_true (mesh_mod_folder_install (folder, source, &error));
  g_assert_no_error (error);
  GListModel *model = mesh_mod_folder_model (folder);
  gint64 deadline = g_get_monotonic_time () + 5 * G_USEC_PER_SEC;
  while (g_list_model_get_n_items (model) < 1 && g_get_monotonic_time () < deadline)
    {
      while (g_main_context_iteration (NULL, FALSE))
        {
        }
      g_usleep (10000);
    }
  g_assert_cmpuint (g_list_model_get_n_items (model), ==, 1);
  g_autoptr (MeshMod) mod = g_list_model_get_item (model, 0);
  g_assert_cmpstr (mesh_mod_name (mod), ==, "Fabric example");
  g_assert_cmpstr (mesh_mod_details (mod)->version, ==, "2.1");
  g_assert_cmpstr (mesh_mod_details (mod)->authors[0], ==, "Dev");
  g_assert_true (mesh_mod_folder_set_enabled (folder, 0, FALSE, &error));
  g_assert_no_error (error);
  g_assert_false (mesh_mod_enabled (mod));
  g_assert_cmpstr (mesh_mod_id (mod), ==, "mymod.jar.disabled");
  MeshModMetadataIndex *index = mesh_mod_folder_metadata (folder);
  g_autoptr (MeshModOrigin) origin = mesh_mod_metadata_index_get (index, mesh_mod_id (mod));
  g_assert_nonnull (origin);
  g_assert_cmpstr (origin->platform, ==, "local");
  g_assert_cmpuint (strlen (origin->sha1), ==, 40);

  MeshModOrigin remote = { .filename = "other.jar", .platform = "modrinth", .project_id = "project", .version_id = "id", .slug = "mymod", .name = "Mod \"Two\"", .version_number = "1.1", .hash_format = "sha512", .hash = "abcdef" };
  g_assert_true (mesh_mod_metadata_index_put (index, &remote, &error));
  g_assert_no_error (error);
  g_assert_true (mesh_mod_metadata_index_load (index, &error));
  g_assert_no_error (error);
  g_autoptr (MeshModOrigin) saved = mesh_mod_metadata_index_find_project (index, "modrinth", "project");
  g_assert_nonnull (saved);
  g_assert_cmpstr (saved->name, ==, remote.name);
  g_assert_cmpstr (saved->version_number, ==, "1.1");
  g_assert_null (saved->sha1);
  g_assert_cmpstr (saved->hash_format, ==, "sha512");
  g_assert_true (mesh_mod_folder_delete (folder, 0, &error));
  g_assert_no_error (error);
  g_assert_cmpuint (g_list_model_get_n_items (model), ==, 0);
  g_autoptr (MeshModOrigin) surviving = mesh_mod_metadata_index_get (index, "other.jar");
  g_assert_nonnull (surviving);

  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

static void
provider_version_choice (void)
{
  static const gchar data[] =
      "[{},"
      "{\"id\":\"bad-date\",\"gameVersions\":[\"1.21\",\"Fabric\"],\"loaders\":[\"fabric\"]},"
      "{\"id\":\"incompatible\",\"fileDate\":\"2027-01-01T00:00:00Z\",\"date_published\":\"2027-01-01T00:00:00Z\",\"gameVersions\":[\"Forge\"],\"loaders\":[\"forge\"]},"
      "{\"id\":\"older\",\"fileDate\":\"2026-05-01T12:00:00+02:00\",\"date_published\":\"2026-05-01T12:00:00+02:00\",\"gameVersions\":[\"1.21\",\"Fabric\"],\"loaders\":[\"fabric\"]},"
      "{\"id\":\"compatible\",\"fileDate\":\"2026-05-01T11:00:00Z\",\"date_published\":\"2026-05-01T11:00:00Z\",\"gameVersions\":[\"1.21\"]}]";
  g_autoptr (GBytes) json = g_bytes_new_static (data, sizeof data - 1);
  g_autoptr (GError) error = NULL;
  g_autoptr (JsonNode) root = mesh_json_parse (json, TRUE, &error);
  g_assert_no_error (error);
  JsonArray *entries = json_node_get_array (root);
  JsonObject *curseforge = mesh_newest_curseforge_file (entries, "fabric");
  JsonObject *modrinth = mesh_newest_modrinth_version (entries, "FABRIC");
  g_assert_cmpstr (json_object_get_string_member (curseforge, "id"), ==, "compatible");
  g_assert_cmpstr (json_object_get_string_member (modrinth, "id"), ==, "compatible");
  g_assert_cmpstr (json_object_get_string_member (mesh_newest_modrinth_version (entries, ""), "id"), ==, "incompatible");
}

static void
provider_query_encoding (void)
{
  const gchar *versions[] = { "1.2+test", "1.3", NULL };
  const gchar *loaders[] = { "fabric", "quilt", "unknown", NULL };
  const gchar *categories[] = { "19", "22", NULL };
  const MeshContentSearch query = { .type = MESH_CONTENT_MOD, .term = "carry on & +#", .sort = 1, .offset = 25, .filters = { .game_versions = versions, .loaders = loaders, .category_ids = categories, .side = MESH_CONTENT_SIDE_CLIENT, .open_source_only = TRUE } };
  g_autofree gchar *curseforge = mesh_curseforge_search_uri (&query);
  g_autofree gchar *modrinth = mesh_modrinth_search_uri (&query);
  g_autoptr (GError) error = NULL;
  g_autoptr (GUri) flame_uri = g_uri_parse (curseforge, G_URI_FLAGS_ENCODED, &error);
  g_assert_no_error (error);
  g_autoptr (GHashTable) flame_params = g_uri_parse_params (g_uri_get_query (flame_uri), -1, "&", G_URI_PARAMS_NONE, &error);
  g_assert_no_error (error);
  g_assert_cmpstr (g_hash_table_lookup (flame_params, "searchFilter"), ==, query.term);
  g_assert_cmpstr (g_hash_table_lookup (flame_params, "gameVersion"), ==, versions[0]);
  g_assert_cmpstr (g_hash_table_lookup (flame_params, "modLoaderTypes"), ==, "[4,5]");
  g_assert_cmpstr (g_hash_table_lookup (flame_params, "categoryIds"), ==, "[19,22]");

  g_autoptr (GUri) modrinth_uri = g_uri_parse (modrinth, G_URI_FLAGS_ENCODED, &error);
  g_assert_no_error (error);
  g_autoptr (GHashTable) modrinth_params = g_uri_parse_params (g_uri_get_query (modrinth_uri), -1, "&", G_URI_PARAMS_NONE, &error);
  g_assert_no_error (error);
  g_assert_cmpstr (g_hash_table_lookup (modrinth_params, "query"), ==, query.term);
  g_assert_cmpstr (g_hash_table_lookup (modrinth_params, "facets"), ==,
                   "[[\"project_type:mod\"],[\"versions:1.2+test\",\"versions:1.3\"],[\"categories:fabric\",\"categories:quilt\",\"categories:unknown\"],"
                   "[\"categories:19\",\"categories:22\"],[\"client_side:required\",\"client_side:optional\"],[\"server_side:optional\",\"server_side:unsupported\"],[\"open_source:true\"]]");
  g_assert_true (mesh_modrinth_is_mrpack_host ("CDN.MODRINTH.COM"));
  g_assert_false (mesh_modrinth_is_mrpack_host ("cdn.modrinth.com.invalid"));
}

static void
modrinth_hash_lookup (void)
{
  g_autofree gchar *present = g_strnfill (128, 'a');
  g_autofree gchar *missing = g_strnfill (128, 'b');
  g_autofree gchar *json = g_strdup_printf ("{\"%s\":{\"files\":[{\"filename\":\"match.jar\",\"hashes\":{\"sha512\":\"%s\"}}]}}",
                                            present, present);
  g_autoptr (GBytes) bytes = g_bytes_new (json, strlen (json));
  g_autoptr (GError) error = NULL;
  g_autoptr (GPtrArray) matches = mesh_modrinth_hash_lookup_parse (bytes, (const gchar *const[]){ missing, present, NULL }, &error);
  g_assert_no_error (error);
  g_assert_cmpuint (matches->len, ==, 2);
  g_assert_null (matches->pdata[0]);
  g_assert_cmpstr (json_object_get_string_member (matches->pdata[1], "filename"), ==, "match.jar");
}

#ifdef MESH_TEST_HTTP
static void
content_finished (MeshTask *task, GMainLoop *loop)
{
  (void) task;
  g_main_loop_quit (loop);
}

static void
run_content_download (MeshTask *task, gboolean cancel)
{
  g_autoptr (GMainLoop) loop = g_main_loop_new (NULL, FALSE);
  g_signal_connect (task, "finished", G_CALLBACK (content_finished), loop);
  g_assert_true (mesh_task_start (task));
  if (cancel)
    g_assert_true (mesh_task_abort (task));
  if (mesh_task_state (task) == MESH_TASK_RUNNING)
    g_main_loop_run (loop);
  g_signal_handlers_disconnect_by_data (task, loop);
}

static void
remote_update (void)
{
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-mod-download-XXXXXX", &error);
  g_assert_no_error (error);
  g_autofree gchar *directory = g_build_filename (root, "mods", NULL);
  g_autofree gchar *source = g_build_filename (root, "download.jar", NULL);
  g_autofree gchar *old_path = g_build_filename (directory, "old.jar.disabled", NULL);
  g_autofree gchar *new_path = g_build_filename (directory, "new.jar.disabled", NULL);
  put (directory, "old.jar.disabled", "old");
  put (root, "download.jar", "new");
  g_autofree gchar *uri = g_filename_to_uri (source, NULL, &error);
  g_assert_no_error (error);

  g_autoptr (MeshModFolder) folder = mesh_mod_folder_new (directory, MESH_MOD_FOLDER_MODS);
  MeshModMetadataIndex *index = mesh_mod_folder_metadata (folder);
  MeshModOrigin old = { .filename = "old.jar", .platform = "modrinth", .project_id = "test", .version_id = "previous", .name = "Example", .slug = "example" };
  g_assert_true (mesh_mod_metadata_index_put (index, &old, &error));
  g_assert_no_error (error);
  g_autofree gchar *old_sidecar = mesh_mod_metadata_index_sidecar (index, old.filename);
  MeshModOrigin incoming = { .filename = "new.jar", .platform = "modrinth", .project_id = "test", .version_id = "incoming", .name = "Example", .slug = "example", .download_url = uri, .file_size = 3 };
  MeshDownloadItem download = { .origin = &incoming };
  g_autoptr (GPtrArray) items = g_ptr_array_new ();
  g_ptr_array_add (items, &download);
  g_autoptr (SoupSession) session = soup_session_new ();
  g_autofree gchar *checksum = g_compute_checksum_for_string (G_CHECKSUM_SHA1, "new", -1);
  g_autofree gchar *incorrect = g_compute_checksum_for_string (G_CHECKSUM_SHA1, "bad", -1);
  for (guint i = 0; i < 3; ++i)
    {
      incoming.sha1 = i == 0 ? incorrect : checksum;
      g_autoptr (GPtrArray) decisions = mesh_mod_install_analyze (items, index);
      MeshInstallDecision *decision = decisions->pdata[0];
      g_assert_cmpint (decision->status, ==, MESH_INSTALL_UPDATE);
      g_assert_cmpstr (decision->item->replaces_filename, ==, "old.jar");
      g_autoptr (GPtrArray) plan = mesh_mod_install_plan (decisions);
      g_autoptr (MeshTask) task = mesh_content_download_task_new (session, folder, plan);
      run_content_download (task, i == 1);
      if (i < 2)
        {
          g_assert_cmpint (mesh_task_state (task), ==, i == 0 ? MESH_TASK_FAILED : MESH_TASK_ABORTED);
          g_assert_true (g_file_test (old_path, G_FILE_TEST_IS_REGULAR));
          g_assert_true (g_file_test (old_sidecar, G_FILE_TEST_IS_REGULAR));
          g_assert_false (g_file_test (new_path, G_FILE_TEST_EXISTS));
        }
      else
        g_assert_cmpint (mesh_task_state (task), ==, MESH_TASK_SUCCEEDED);
    }
  g_assert_false (g_file_test (old_path, G_FILE_TEST_EXISTS));
  g_assert_false (g_file_test (old_sidecar, G_FILE_TEST_EXISTS));
  g_assert_true (g_file_test (new_path, G_FILE_TEST_IS_REGULAR));
  g_autoptr (MeshModOrigin) stored = mesh_mod_metadata_index_find_project (index, "modrinth", "test");
  g_assert_cmpstr (stored->filename, ==, "new.jar");
  g_assert_cmpstr (stored->version_id, ==, "incoming");
  g_assert_cmpstr (stored->sha1, ==, checksum);
  GListModel *model = mesh_mod_folder_model (folder);
  gint64 deadline = g_get_monotonic_time () + 5 * G_USEC_PER_SEC;
  while (g_list_model_get_n_items (model) < 1 && g_get_monotonic_time () < deadline)
    {
      while (g_main_context_iteration (NULL, FALSE))
        {
        }
      g_usleep (10000);
    }
  g_assert_cmpuint (g_list_model_get_n_items (model), ==, 1);
  g_autoptr (MeshMod) mod = g_list_model_get_item (model, 0);
  g_assert_false (mesh_mod_enabled (mod));
  g_autoptr (GPtrArray) same = mesh_mod_install_analyze (items, index);
  MeshInstallDecision *decision = same->pdata[0];
  g_assert_cmpint (decision->status, ==, MESH_INSTALL_ALREADY_INSTALLED);
  g_autoptr (GPtrArray) plan = mesh_mod_install_plan (same);
  g_assert_cmpuint (plan->len, ==, 0);
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}
#endif

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add_func ("/mod-folder/copy-directory", copy_folder);
  g_test_add_func ("/mod-folder/installation-and-provenance", mod_install_and_sidecars);
  g_test_add_func ("/mod-folder/provider-version-choice", provider_version_choice);
  g_test_add_func ("/mod-folder/provider-query-encoding", provider_query_encoding);
  g_test_add_func ("/mod-folder/modrinth-hash-lookup", modrinth_hash_lookup);
#ifdef MESH_TEST_HTTP
  g_test_add_func ("/mod-folder/remote-update", remote_update);
#endif
  return g_test_run ();
}
