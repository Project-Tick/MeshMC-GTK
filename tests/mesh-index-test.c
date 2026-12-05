#include <string.h>

#include "mesh-file-system.h"
#include "mesh-index.h"
#include "mesh-launch-profile.h"
#include "mesh-onesix-version-format.h"
#ifdef MESH_META_HTTP
#include <libsoup/soup.h>
#endif

static const gchar *const version =
    "{\"formatVersion\":1,\"uid\":\"net.test\",\"version\":\"1.0\",\"releaseTime\":\"2026-11-01T00:00:00+00:00\","
    "\"name\":\"Old Pack\",\"type\":\"release\",\"mcVersion\":\"1.20.1\",\"processArguments\":\"legacy\","
    "\"+jarMods\":[{\"name\":\"test.jar\",\"originalName\":\"Test mod\"}],\"+tweakers\":[\"TestTweaker\"],"
    "\"mainJar\":{\"name\":\"com.example:jar:1.0\",\"MMC-absulute_url\":\"https://example.org/game.jar\"}}";

static gboolean
apply_text (MeshMetaEntity *entity, const gchar *text, GError **error)
{
  g_autoptr (GBytes) bytes = g_bytes_new_static (text, strlen (text));
  return mesh_meta_entity_apply (entity, bytes, error);
}
static gchar *
listing (const gchar *sha)
{
  return g_strdup_printf ("{\"formatVersion\":1,\"uid\":\"net.test\",\"name\":\"Example\",\"versions\":["
                          "{\"version\":\"1.0\",\"releaseTime\":\"2026-11-01T00:00:00+00:00\",\"type\":\"release\",\"recommended\":true,\"sha256\":\"%s\"},"
                          "{\"version\":\"2.0\",\"releaseTime\":\"2026-11-02T00:00:00Z\",\"type\":\"snapshot\",\"sha256\":\"%s\"}]}",
                          sha, sha);
}
static gchar *
root_index (const gchar *sha)
{
  return g_strdup_printf ("{\"formatVersion\":1,\"packages\":[{\"uid\":\"net.test\",\"sha256\":\"%s\"}]}", sha);
}

static void
index_identity (void)
{
  g_autoptr (GError) error = NULL;
  g_autoptr (MeshMetaSource) source = mesh_meta_source_new (NULL, NULL, NULL, NULL, NULL);
  g_autoptr (MeshMetaIndex) index = mesh_meta_index_new (source);
  MeshMetaEntity *root = mesh_meta_index_entity (index);
  g_autoptr (MeshMetaVersionList) early = mesh_meta_index_get (index, "net.test");
  g_assert_nonnull (early);
  g_assert_true (mesh_meta_index_has_uid (index, "net.test"));
  g_assert_false (mesh_meta_index_has_uid (index, "unknown"));
  g_assert_null (mesh_meta_index_get (index, "../bad"));
  g_autofree gchar *a = g_strnfill (64, 'a');
  g_autofree gchar *b = g_strnfill (64, 'b');
  g_autofree gchar *first = root_index (a);
  g_autofree gchar *second = root_index (b);
  g_assert_true (apply_text (root, first, &error));
  g_assert_no_error (error);
  g_autoptr (MeshMetaVersionList) row = g_list_model_get_item (mesh_meta_index_packages (index), 0);
  g_assert_true (row == early);
  g_assert_cmpstr (mesh_meta_entity_sha256 (mesh_meta_version_list_entity (early)), ==, a);
  g_assert_true (apply_text (root, second, &error));
  g_assert_no_error (error);
  g_assert_cmpstr (mesh_meta_entity_sha256 (mesh_meta_version_list_entity (early)), ==, b);
  g_assert_false (apply_text (root, "{\"formatVersion\":1,\"packages\":[{\"uid\":\"other\"}]}", &error));
  g_assert_nonnull (error);
  g_clear_error (&error);
  g_assert_false (apply_text (root, "{\"formatVersion\":1,\"packages\":[{\"uid\":\"other\",\"sha256\":\"ab\"}]}", &error));
  g_assert_nonnull (error);
  g_clear_error (&error);
  g_assert_false (mesh_meta_index_has_uid (index, "other"));
  g_assert_cmpuint (g_list_model_get_n_items (mesh_meta_index_packages (index)), ==, 1);
}

static void
versions (void)
{
  g_autoptr (GError) error = NULL;
  g_autoptr (MeshMetaSource) source = mesh_meta_source_new (NULL, NULL, NULL, NULL, NULL);
  g_autoptr (MeshMetaVersionList) list = mesh_meta_version_list_new (source, NULL, "net.test");
  MeshMetaEntity *entity = mesh_meta_version_list_entity (list);
  g_autoptr (MeshMetaVersion) early = mesh_meta_version_list_get (list, "1.0");
  g_autofree gchar *sha = g_compute_checksum_for_string (G_CHECKSUM_SHA256, version, -1);
  g_autofree gchar *text = listing (sha);
  g_assert_true (apply_text (entity, text, &error));
  g_assert_no_error (error);
  g_assert_true (mesh_version_list_is_loaded (MESH_VERSION_LIST (list)));
  g_autoptr (MeshBaseVersion) latest = g_list_model_get_item (mesh_version_list_model (MESH_VERSION_LIST (list)), 0);
  g_autoptr (MeshBaseVersion) recommended = mesh_version_list_get_recommended (MESH_VERSION_LIST (list));
  g_assert_true (recommended == MESH_BASE_VERSION (early));
  g_assert_cmpstr (mesh_base_version_descriptor (latest), ==, "2.0");
  g_assert_cmpstr (mesh_meta_entity_sha256 (mesh_meta_version_entity (early)), ==, sha);
  g_assert_true (apply_text (entity, text, &error));
  g_autoptr (MeshMetaVersion) same = mesh_meta_version_list_get (list, "2.0");
  g_assert_true (MESH_BASE_VERSION (same) == latest);
  g_autoptr (MeshVersionProxy) proxy = mesh_meta_version_list_proxy (list);
  g_assert_cmpint (mesh_version_proxy_find (proxy, "2.0"), ==, 0);
  g_assert_cmpint (mesh_version_proxy_recommended (proxy), ==, 1);
  g_assert_true (apply_text (mesh_meta_version_entity (early), version, &error));
  g_assert_no_error (error);
  g_assert_true (mesh_meta_entity_current (mesh_meta_version_entity (early)));
  g_assert_cmpstr (mesh_base_version_name (MESH_BASE_VERSION (early)), ==, "Old Pack");
  MeshVersionFile *file = mesh_meta_version_file (early);
  g_assert_nonnull (file);
  g_assert_nonnull (strstr (mesh_version_file_string (file, "minecraftArguments"), "auth_session"));
  g_autoptr (MeshLaunchProfile) profile = mesh_launch_profile_new (MESH_OS_LINUX);
  mesh_launch_profile_apply (profile, file);
  const GPtrArray *jarmods = mesh_launch_profile_libraries (profile, MESH_VERSION_JAR_MODS);
  g_assert_cmpuint (jarmods->len, ==, 1);
  g_autofree gchar *display = mesh_library_display_name (jarmods->pdata[0], MESH_OS_LINUX);
  g_assert_cmpstr (display, ==, "Test mod");
  g_autoptr (GPtrArray) main_jar = mesh_library_files (mesh_launch_profile_main_jar (profile), MESH_OS_LINUX, NULL, NULL);
  g_assert_cmpuint (main_jar->len, ==, 1);
  g_assert_cmpstr (((MeshLibraryFile *) main_jar->pdata[0])->uri, ==, "https://example.org/game.jar");
  GPtrArray *requirements = mesh_meta_version_requires (early);
  g_assert_cmpuint (requirements->len, ==, 1);
  const MeshMetaRequirement *req = requirements->pdata[0];
  g_assert_cmpstr (req->uid, ==, "net.minecraft");
  g_assert_cmpstr (req->equals, ==, "1.20.1");
  g_autoptr (JsonNode) serialized = mesh_onesix_version_write (file);
  JsonObject *jar = json_object_get_object_member (json_node_get_object (serialized), "mainJar");
  g_assert_cmpstr (json_object_get_string_member (jar, "MMC-absoluteUrl"), ==, "https://example.org/game.jar");
  g_assert_cmpuint (json_array_get_length (json_object_get_array_member (json_node_get_object (serialized), "jarMods")), ==, 1);
}

static void
put (const gchar *root, const gchar *name, const gchar *text)
{
  g_autofree gchar *path = g_build_filename (root, name, NULL);
  g_autoptr (GBytes) bytes = g_bytes_new_static (text, strlen (text));
  g_autoptr (GError) error = NULL;
  g_assert_true (mesh_fs_write (path, bytes, &error));
  g_assert_no_error (error);
}

static void
local (void)
{
  g_autoptr (GError) error = NULL;
  g_autofree gchar *directory = g_dir_make_tmp ("meshmc-meta-local-XXXXXX", &error);
  g_assert_no_error (error);
  g_autoptr (MeshMetaSource) source = mesh_meta_source_new (directory, NULL, NULL, NULL, NULL);
  g_autoptr (MeshMetaIndex) index = mesh_meta_index_new (source);
  g_autoptr (MeshMetaVersionList) list = mesh_meta_index_get (index, "net.test");
  MeshMetaEntity *entity = mesh_meta_version_list_entity (list);
  g_autofree gchar *stub = g_strnfill (64, 'a');
  g_autofree gchar *text = listing (stub);
  put (directory, "net.test/index.json", text);
  g_assert_true (mesh_meta_entity_load_local (entity, &error));
  g_assert_no_error (error);
  g_assert_false (mesh_meta_entity_current (entity));
  g_autofree gchar *sha = g_compute_checksum_for_string (G_CHECKSUM_SHA256, text, -1);
  mesh_meta_entity_set_sha256 (entity, sha);
  g_assert_true (mesh_meta_entity_current (entity));
  mesh_meta_entity_set_sha256 (entity, stub);
  g_assert_false (mesh_meta_entity_current (entity));
  g_assert_true (mesh_meta_entity_loaded (entity));
  g_assert_true (mesh_fs_remove (directory, &error));
  g_assert_no_error (error);
}

#ifdef MESH_META_HTTP
typedef struct
{
  GMainLoop *loop;
  guint submitted;
  guint done;
} Wait;

static void
loaded (GObject *source, GAsyncResult *result, gpointer data)
{
  Wait *wait = data;
  g_autoptr (GError) error = NULL;
  g_assert_true (mesh_meta_entity_load_finish (MESH_META_ENTITY (source), result, &error));
  g_assert_no_error (error);
  if (++wait->done == wait->submitted)
    g_main_loop_quit (wait->loop);
}

static void
mirrors_and_validation (void)
{
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-meta-online-XXXXXX", &error);
  g_assert_no_error (error);
  g_autofree gchar *cache_path = g_build_filename (root, "cache", NULL);
  g_autofree gchar *first = g_build_filename (root, "first", NULL);
  g_autofree gchar *second = g_build_filename (root, "second", NULL);
  g_autofree gchar *sha = g_compute_checksum_for_string (G_CHECKSUM_SHA256, version, -1);
  g_autofree gchar *list_json = listing (sha);
  g_autofree gchar *list_sha = g_compute_checksum_for_string (G_CHECKSUM_SHA256, list_json, -1);
  g_autofree gchar *index_json = root_index (list_sha);
  put (first, "index.json", "{\"formatVersion\":1,\"packages\":[{\"uid\":\"net.test\"}]}");
  put (second, "index.json", index_json);
  put (first, "net.test/index.json", "{\"broken\":true}");
  put (second, "net.test/index.json", list_json);
  put (first, "net.test/1.0.json", "{\"broken\":true}");
  put (second, "net.test/1.0.json", version);
  g_autofree gchar *first_uri = g_filename_to_uri (first, NULL, &error);
  g_assert_no_error (error);
  g_autofree gchar *second_uri = g_filename_to_uri (second, NULL, &error);
  g_assert_no_error (error);
  const gchar *uris[] = { first_uri, second_uri, NULL };
  g_autoptr (SoupSession) session = soup_session_new ();
  g_autofree gchar *cache_index = g_build_filename (root, "metacache.json", NULL);
  g_autoptr (MeshHttpCache) cache = mesh_http_cache_new (cache_index);
  g_autoptr (MeshMetaSource) service = mesh_meta_source_new (cache_path, session, cache, NULL, uris);
  g_autoptr (MeshMetaIndex) index = mesh_meta_index_new (service);
  g_autoptr (MeshMetaVersion) item = mesh_meta_index_get_version (index, "net.test", "1.0");
  MeshMetaEntity *entity = mesh_meta_version_entity (item);
  g_autoptr (GMainLoop) loop = g_main_loop_new (NULL, FALSE);
  Wait wait = { .loop = loop, .submitted = 2 };
  mesh_meta_entity_load_async (entity, MESH_NET_ONLINE, NULL, loaded, &wait);
  mesh_meta_entity_load_async (entity, MESH_NET_ONLINE, NULL, loaded, &wait);
  g_main_loop_run (loop);
  g_assert_true (mesh_meta_entity_current (entity));
  g_assert_nonnull (mesh_meta_version_file (item));
  g_autofree gchar *cached = g_build_filename (cache_path, "net.test", "1.0.json", NULL);
  g_autoptr (GBytes) good = mesh_fs_read (cached, &error);
  g_assert_no_error (error);
  const gchar *invalid = "{\"formatVersion\":1,\"uid\":\"wrong\",\"version\":\"1.0\",\"releaseTime\":\"2026-11-01T00:00:00Z\"}";
  put (first, "net.test/1.0.json", invalid);
  put (second, "net.test/1.0.json", invalid);
  g_autofree gchar *invalid_sha = g_compute_checksum_for_string (G_CHECKSUM_SHA256, invalid, -1);
  mesh_meta_entity_set_sha256 (entity, invalid_sha);
  wait = (Wait){ .loop = loop, .submitted = 1 };
  mesh_meta_entity_load_async (entity, MESH_NET_ONLINE, NULL, loaded, &wait);
  g_main_loop_run (loop);
  g_autoptr (GBytes) after = mesh_fs_read (cached, &error);
  g_assert_no_error (error);
  g_assert_true (g_bytes_equal (good, after));
  g_assert_false (mesh_meta_entity_current (entity));
  g_assert_true (mesh_meta_entity_loaded (entity));
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}
#endif

gint
main (gint argc, gchar **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add_func ("/metadata/index-identity", index_identity);
  g_test_add_func ("/metadata/versions", versions);
  g_test_add_func ("/metadata/local", local);
#ifdef MESH_META_HTTP
  g_test_add_func ("/metadata/mirrors-and-validation", mirrors_and_validation);
#endif
  return g_test_run ();
}
