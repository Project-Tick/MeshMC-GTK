#include "mesh-atl-pack-index.h"
#include "mesh-atl-pack-install-task.h"
#include "mesh-atl-pack-manifest.h"
#include "mesh-file-system.h"
#include "mesh-ini-file.h"
#include "mesh-instance-task.h"
#include "mesh-json.h"
#include "mesh-pack-contents.h"
#include "mesh-zip.h"

static void
put (const gchar *root, const gchar *relative, const gchar *text)
{
  g_autofree gchar *path = g_build_filename (root, relative, NULL);
  g_autoptr (GBytes) bytes = g_bytes_new (text, strlen (text));
  g_autoptr (GError) error = NULL;
  g_assert_true (mesh_fs_write (path, bytes, &error));
  g_assert_no_error (error);
}

static void
assert_contents (const gchar *folder, const gchar *relative, const gchar *expected)
{
  g_autofree gchar *path = g_build_filename (folder, relative, NULL);
  g_autofree gchar *text = NULL;
  g_autoptr (GError) error = NULL;
  g_assert_true (g_file_get_contents (path, &text, NULL, &error));
  g_assert_no_error (error);
  g_assert_cmpstr (text, ==, expected);
}

static JsonObject *
object_from_string (const gchar *text)
{
  g_autoptr (GError) error = NULL;
  g_autoptr (GBytes) bytes = g_bytes_new_static (text, strlen (text));
  g_autoptr (JsonNode) node = mesh_json_parse (bytes, TRUE, &error);
  g_assert_no_error (error);
  JsonObject *object = mesh_json_require_object (node, "fixture", &error);
  g_assert_no_error (error);
  return json_object_ref (object);
}

static void
index_parse (void)
{
  g_autoptr (GError) error = NULL;
  g_autoptr (JsonObject) full = object_from_string ("{\"id\": 5, \"name\": \"Sky Factory 4!\", \"description\": \"desc\","
                                                    "\"position\": 3, \"type\": \"private\", \"system\": true,"
                                                    "\"versions\": [{\"version\": \"4.1.0\", \"minecraft\": \"1.12.2\"},"
                                                    "{\"version\": \"4.2.0\", \"minecraft\": \"1.16.5\"}]}");
  g_autoptr (MeshAtlPack) pack = mesh_atl_index_parse_pack (full, &error);
  g_assert_no_error (error);
  g_assert_nonnull (pack);
  g_assert_cmpint (pack->id, ==, 5);
  g_assert_cmpint (pack->position, ==, 3);
  g_assert_cmpstr (pack->name, ==, "Sky Factory 4!");
  g_assert_cmpstr (pack->safe_name, ==, "SkyFactory4");
  g_assert_cmpstr (pack->description, ==, "desc");
  g_assert_true (pack->private_pack);
  g_assert_true (pack->system);
  g_assert_cmpuint (pack->versions->len, ==, 2);
  const MeshAtlVersion *first = pack->versions->pdata[0];
  const MeshAtlVersion *second = pack->versions->pdata[1];
  g_assert_cmpstr (first->name, ==, "4.1.0");
  g_assert_cmpstr (first->minecraft, ==, "1.12.2");
  g_assert_cmpstr (second->name, ==, "4.2.0");
  g_assert_cmpstr (second->minecraft, ==, "1.16.5");

  g_autoptr (JsonObject) minimal = object_from_string ("{\"id\": 1, \"name\": \"P\", \"versions\": []}");
  g_autoptr (MeshAtlPack) plain = mesh_atl_index_parse_pack (minimal, &error);
  g_assert_no_error (error);
  g_assert_cmpstr (plain->description, ==, "");
  g_assert_cmpint (plain->position, ==, 0);
  g_assert_false (plain->private_pack);
  g_assert_false (plain->system);
  g_assert_cmpuint (plain->versions->len, ==, 0);

  const gchar *const invalid[] = {
    "{\"name\": \"P\", \"versions\": []}",
    "{\"id\": 1, \"versions\": []}",
    "{\"id\": 1, \"name\": \"P\"}",
    "{\"id\": 1, \"name\": \"P\", \"versions\": [{\"version\": \"v\"}]}",
    "{\"id\": \"one\", \"name\": \"P\", \"versions\": []}",
  };
  for (guint i = 0; i < G_N_ELEMENTS (invalid); ++i)
    {
      g_autoptr (JsonObject) broken = object_from_string (invalid[i]);
      g_autoptr (MeshAtlPack) rejected = mesh_atl_index_parse_pack (broken, &error);
      g_assert_null (rejected);
      g_assert_nonnull (error);
      g_clear_error (&error);
    }
}

static void
mod_directory (void)
{
  g_assert_cmpstr (mesh_atl_mod_directory (NULL, "1.20.1", NULL), ==, NULL);
  g_assert_cmpstr (mesh_atl_mod_directory ("unknown", "1.20.1", NULL), ==, NULL);
  g_assert_cmpstr (mesh_atl_mod_directory ("root", "1.20.1", NULL), ==, "");
  g_assert_cmpstr (mesh_atl_mod_directory ("forge", "1.20.1", NULL), ==, "jarmods");
  g_assert_cmpstr (mesh_atl_mod_directory ("jar", "1.20.1", NULL), ==, "jarmods");
  g_assert_cmpstr (mesh_atl_mod_directory ("MODS", "1.20.1", NULL), ==, "mods");
  g_assert_cmpstr (mesh_atl_mod_directory ("plugins", "1.20.1", NULL), ==, "plugins");
  g_assert_cmpstr (mesh_atl_mod_directory ("texturepackextract", "1.20.1", NULL), ==, "texturepacks/extracted");
  g_assert_cmpstr (mesh_atl_mod_directory ("resourcepackextract", "1.20.1", NULL), ==, "resourcepacks/extracted");
  for (guint i = 0; i < 2; ++i)
    {
      gchar *owned = NULL;
      const gchar *directory = mesh_atl_mod_directory (i ? "depandency" : "dependency", "1.20.1", &owned);
      g_assert_cmpstr (directory, ==, "mods/1.20.1");
      g_assert_cmpstr (owned, ==, "mods/1.20.1");
      g_free (owned);
    }
}

static void
manifest_errors (void)
{
  const gchar *const invalid[] = {
    "{\"minecraft\": \"1.12.2\"}",
    "{\"version\": \"1.0\"}",
    "{\"version\": \"1.0\", \"minecraft\": \"1.12.2\", \"mods\": {}}",
    "{\"version\": \"1.0\", \"minecraft\": \"1.12.2\", \"mods\": [{\"file\": \"a.jar\"}]}",
    "{\"version\": \"1.0\", \"minecraft\": \"1.12.2\", \"mods\": [{\"file\": \"a.jar\", \"url\": \"https://example.test/a.jar\"}]}",
    "{\"version\": \"1.0\", \"minecraft\": \"1.12.2\", \"libraries\": [\"jar\"]}",
    "{not json",
  };
  g_autoptr (GError) error = NULL;
  for (guint i = 0; i < G_N_ELEMENTS (invalid); ++i)
    {
      g_autoptr (GBytes) bytes = g_bytes_new_static (invalid[i], strlen (invalid[i]));
      g_assert_null (mesh_atl_manifest_parse (bytes, &error));
      g_assert_nonnull (error);
      g_clear_error (&error);
    }
}

static void
manifest_uri (void)
{
  g_autofree gchar *uri = mesh_atl_manifest_uri ("Pack One", "1.2");
  g_assert_nonnull (g_str_has_suffix (uri, "packs/Pack%20One/versions/1.2/Configs.json") ? uri : NULL);
}

typedef struct
{
  GMainLoop *loop;
  GError *error;
  gboolean success;
} AtlResult;

static void
atl_finished (GObject *source, GAsyncResult *result, gpointer data)
{
  AtlResult *state = data;
  state->success = mesh_instance_task_run_finish (MESH_INSTANCE_TASK (source), result, &state->error);
  g_main_loop_quit (state->loop);
}

static gboolean
run_atl (const MeshAtlInstallOptions *options, const gchar *stage, GError **error)
{
  g_autoptr (MeshInstanceTask) task = mesh_atl_install_new (options);
  g_assert_nonnull (task);
  const MeshInstanceTaskOptions target = { .staging_path = stage, .name = "Fixture", .icon = "default" };
  mesh_instance_task_configure (task, &target);
  g_autoptr (GMainLoop) loop = g_main_loop_new (NULL, FALSE);
  AtlResult state = { .loop = loop };
  mesh_instance_task_run_async (task, NULL, atl_finished, &state);
  g_main_loop_run (loop);
  if (!state.success)
    {
      g_assert_nonnull (state.error);
      g_propagate_error (error, state.error);
    }
  return state.success;
}

static gchar *
file_uri (const gchar *root, const gchar *name)
{
  g_autofree gchar *path = g_build_filename (root, name, NULL);
  g_autoptr (GError) error = NULL;
  gchar *uri = g_filename_to_uri (path, NULL, &error);
  g_assert_no_error (error);
  return uri;
}

static void
install (void)
{
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-atl-install-XXXXXX", &error);
  g_assert_no_error (error);
  put (root, "plain.jar", "plain mod");
  put (root, "extra.jar", "extra mod");
  put (root, "server.jar", "server side");
  put (root, "jarmod.jar", "jar mod");
  put (root, "lib.jar", "library");
  put (root, "short.jar", "short library");
  g_autoptr (GBytes) first = g_bytes_new_static ("one", 3);
  g_autoptr (GBytes) second = g_bytes_new_static ("two", 3);
  g_autoptr (GBytes) outside = g_bytes_new_static ("out", 3);
  g_autoptr (GBytes) texture = g_bytes_new_static ("texture", 7);
  g_autoptr (GBytes) nested = g_bytes_new_static ("nested", 6);
  const MeshZipEntry bundle_entries[] = {
    { .name = "inner/one.txt", .contents = first },
    { .name = "inner/two.txt", .contents = second },
    { .name = "outside.txt", .contents = outside },
  };
  const MeshZipEntry all_entries[] = {
    { .name = "tex.png", .contents = texture },
  };
  const MeshZipEntry decomp_entries[] = {
    { .name = "nested.txt", .contents = nested },
  };
  g_autofree gchar *bundle = g_build_filename (root, "bundle.zip", NULL);
  g_autofree gchar *everything = g_build_filename (root, "all.zip", NULL);
  g_autofree gchar *decomp = g_build_filename (root, "decomp.zip", NULL);
  g_assert_true (mesh_zip_write (bundle, bundle_entries, G_N_ELEMENTS (bundle_entries), NULL, NULL, NULL, &error));
  g_assert_no_error (error);
  g_assert_true (mesh_zip_write (everything, all_entries, G_N_ELEMENTS (all_entries), NULL, NULL, NULL, &error));
  g_assert_no_error (error);
  g_assert_true (mesh_zip_write (decomp, decomp_entries, G_N_ELEMENTS (decomp_entries), NULL, NULL, NULL, &error));
  g_assert_no_error (error);

  g_autofree gchar *plain_uri = file_uri (root, "plain.jar");
  g_autofree gchar *extra_uri = file_uri (root, "extra.jar");
  g_autofree gchar *server_uri = file_uri (root, "server.jar");
  g_autofree gchar *jar_uri = file_uri (root, "jarmod.jar");
  g_autofree gchar *bundle_uri = file_uri (root, "bundle.zip");
  g_autofree gchar *all_uri = file_uri (root, "all.zip");
  g_autofree gchar *decomp_uri = file_uri (root, "decomp.zip");
  g_autofree gchar *lib_uri = file_uri (root, "lib.jar");
  g_autofree gchar *short_uri = file_uri (root, "short.jar");
  g_autofree gchar *md5 = g_compute_checksum_for_string (G_CHECKSUM_MD5, "plain mod", -1);
  g_autofree gchar *manifest_text = g_strdup_printf (
      "{\"version\": \"1.2\", \"minecraft\": \"1.20.1\", \"noConfigs\": true,"
      "\"loader\": {\"type\": \"forge\", \"metadata\": {\"version\": \"47.3.0\"}},"
      "\"mods\": ["
      "{\"client\": true, \"name\": \"plain\", \"type\": \"mods\", \"file\": \"plain.jar\", \"url\": \"%s\", \"download\": \"direct\", \"md5\": \"%s\"},"
      "{\"name\": \"server-side\", \"type\": \"mods\", \"file\": \"server.jar\", \"url\": \"%s\", \"download\": \"direct\"},"
      "{\"client\": true, \"optional\": true, \"name\": \"extra\", \"type\": \"mods\", \"file\": \"extra.jar\", \"url\": \"%s\", \"download\": \"direct\"},"
      "{\"client\": true, \"name\": \"village\", \"type\": \"millenaire\", \"file\": \"village.zip\", \"url\": \"https://example.test/village.zip\", \"download\": \"direct\"},"
      "{\"client\": true, \"name\": \"jarmod\", \"type\": \"forge\", \"file\": \"jarmod.jar\", \"url\": \"%s\", \"download\": \"direct\"},"
      "{\"client\": true, \"name\": \"bundle\", \"type\": \"extract\", \"file\": \"bundle.zip\", \"url\": \"%s\", \"download\": \"direct\", \"extractTo\": \"mods\", \"extractFolder\": \"%%s%%inner\"},"
      "{\"client\": true, \"name\": \"everything\", \"type\": \"resourcepackextract\", \"file\": \"all.zip\", \"url\": \"%s\", \"download\": \"direct\", \"extractTo\": \"resourcepacks\", \"extractFolder\": \"\"},"
      "{\"client\": true, \"name\": \"single\", \"type\": \"decomp\", \"file\": \"decomp.zip\", \"url\": \"%s\", \"download\": \"direct\", \"decompType\": \"mods\", \"decompFile\": \"nested.txt\"}"
      "],"
      "\"libraries\": ["
      "{\"file\": \"lib.jar\", \"url\": \"%s\", \"download\": \"direct\", \"server\": \"net/minecraftforge/forge/1.20.1-47.3.0/forge.jar\"},"
      "{\"file\": \"short.jar\", \"url\": \"%s\", \"download\": \"direct\", \"server\": \"tiny/file.jar\"}"
      "],"
      "\"mainClass\": {\"mainClass\": \"net.demo.Main\"},"
      "\"extraArguments\": {\"arguments\": \"--tweakClass a.b.C --tweakClass=d.e.F --extra\"}}",
      plain_uri, md5, server_uri, extra_uri, jar_uri, bundle_uri, all_uri, decomp_uri, lib_uri, short_uri);
  JsonObject *manifest = object_from_string (manifest_text);

  const MeshAtlInstallOptions options = { .pack = "Sky Factory 4", .version = "1.2", .manifest = manifest };
  g_autofree gchar *stage = g_build_filename (root, "instance", NULL);
  g_assert_true (run_atl (&options, stage, &error));
  g_assert_no_error (error);

  assert_contents (stage, ".minecraft/mods/plain.jar", "plain mod");
  assert_contents (stage, ".minecraft/mods/one.txt", "one");
  assert_contents (stage, ".minecraft/mods/two.txt", "two");
  assert_contents (stage, ".minecraft/mods/nested.txt", "nested");
  assert_contents (stage, ".minecraft/resourcepacks/extracted/tex.png", "texture");
  /* The jarmod is installed under a generated name next to its patch. */
  g_autofree gchar *jarmods = g_build_filename (stage, "jarmods", NULL);
  GDir *jars = g_dir_open (jarmods, 0, &error);
  g_assert_no_error (error);
  const gchar *installed_jar = g_dir_read_name (jars);
  g_assert_nonnull (installed_jar);
  assert_contents (jarmods, installed_jar, "jar mod");
  g_assert_null (g_dir_read_name (jars));
  g_dir_close (jars);
  const gchar *const absent[] = {
    ".minecraft/mods/server.jar",
    ".minecraft/mods/extra.jar",
    ".minecraft/mods/outside.txt",
    ".atl-jars",
    ".atl-mod.zip",
  };
  for (guint i = 0; i < G_N_ELEMENTS (absent); ++i)
    {
      g_autofree gchar *path = g_build_filename (stage, absent[i], NULL);
      g_assert_false (g_file_test (path, G_FILE_TEST_EXISTS));
    }

  g_autoptr (GHashTable) components = mesh_pack_export_components (stage, &error);
  g_assert_no_error (error);
  /* The version-less jarmod component is present in the profile but not in the version map. */
  g_assert_cmpuint (g_hash_table_size (components), ==, 3);
  g_assert_cmpstr (g_hash_table_lookup (components, "net.minecraft"), ==, "1.20.1");
  g_assert_cmpstr (g_hash_table_lookup (components, "net.minecraftforge"), ==, "47.3.0");
  g_assert_cmpstr (g_hash_table_lookup (components, "org.gnome.gitlab.msduman.meshmc.atlauncher.pack"), ==, "1");
  g_autofree gchar *profile_path = g_build_filename (stage, "mmc-pack.json", NULL);
  g_autofree gchar *profile_text = NULL;
  g_assert_true (g_file_get_contents (profile_path, &profile_text, NULL, &error));
  g_assert_no_error (error);
  g_autoptr (JsonObject) profile = object_from_string (profile_text);
  JsonArray *installed = json_object_get_array_member (profile, "components");
  g_assert_cmpuint (json_array_get_length (installed), ==, 4);
  gboolean jar_component = FALSE;
  for (guint i = 0; i < json_array_get_length (installed); ++i)
    if (g_str_has_prefix (json_object_get_string_member (json_array_get_object_element (installed, i), "uid"),
                          "org.gnome.gitlab.msduman.meshmc.jarmod."))
      jar_component = TRUE;
  g_assert_true (jar_component);

  g_autofree gchar *patch_path = g_build_filename (stage, "patches", "org.gnome.gitlab.msduman.meshmc.atlauncher.pack.json", NULL);
  g_autofree gchar *patch_text = NULL;
  g_assert_true (g_file_get_contents (patch_path, &patch_text, NULL, &error));
  g_assert_no_error (error);
  g_autoptr (JsonObject) patch = object_from_string (patch_text);
  JsonArray *records = json_object_get_array_member (patch, "libraries");
  g_assert_cmpuint (json_array_get_length (records), ==, 2);
  JsonObject *maven = json_array_get_object_element (records, 0);
  g_assert_cmpstr (json_object_get_string_member (maven, "name"), ==, "net.minecraftforge:forge:1.20.1-47.3.0");
  g_assert_cmpstr (json_object_get_string_member (maven, "MMC-absoluteUrl"), ==, lib_uri);
  JsonObject *hashed = json_array_get_object_element (records, 1);
  g_autofree gchar *digest = g_compute_checksum_for_string (G_CHECKSUM_SHA1, short_uri, -1);
  g_autofree gchar *expected_name = g_strdup_printf ("org.gnome.gitlab.msduman.meshmc.atlauncher:%s:1", digest);
  g_assert_cmpstr (json_object_get_string_member (hashed, "name"), ==, expected_name);
  g_assert_cmpstr (json_object_get_string_member (patch, "mainClass"), ==, "net.demo.Main");
  JsonArray *tweakers = json_object_get_array_member (patch, "+tweakers");
  g_assert_cmpuint (json_array_get_length (tweakers), ==, 2);
  g_assert_cmpstr (json_array_get_string_element (tweakers, 0), ==, "a.b.C");
  g_assert_cmpstr (json_array_get_string_element (tweakers, 1), ==, "d.e.F");

  g_autofree gchar *cfg_path = g_build_filename (stage, "instance.cfg", NULL);
  g_autoptr (GHashTable) ini = mesh_ini_read (cfg_path, &error);
  g_assert_no_error (error);
  g_assert_cmpstr (g_hash_table_lookup (ini, "PackProvider"), ==, "atlauncher");
  g_assert_cmpstr (g_hash_table_lookup (ini, "PackName"), ==, "Sky Factory 4");
  g_assert_cmpstr (g_hash_table_lookup (ini, "PackVersionLabel"), ==, "1.2");
  g_autofree gchar *source_uri = mesh_atl_manifest_uri ("Sky Factory 4", "1.2");
  g_assert_cmpstr (g_hash_table_lookup (ini, "PackSourceUrl"), ==, source_uri);

  g_autoptr (GPtrArray) contents = mesh_pack_contents_read (stage, &error);
  g_assert_no_error (error);
  const gchar *const expected[] = {
    "mods/nested.txt",
    "mods/one.txt",
    "mods/plain.jar",
    "mods/two.txt",
    "resourcepacks/extracted/tex.png",
    NULL,
  };
  for (guint i = 0; expected[i]; ++i)
    g_assert_true (g_ptr_array_find_with_equal_func (contents, expected[i], g_str_equal, NULL));

  /* Optional mods are installed only when selected; the loader version can be pinned. */
  const gchar *const selected[] = { "extra", NULL };
  const MeshAtlInstallOptions with_optional = {
    .pack = "Sky Factory 4",
    .version = "1.2",
    .loader_version = "47.9.9",
    .optional_mods = selected,
    .manifest = manifest,
  };
  g_autofree gchar *optional_stage = g_build_filename (root, "instance-optional", NULL);
  g_assert_true (run_atl (&with_optional, optional_stage, &error));
  g_assert_no_error (error);
  assert_contents (optional_stage, ".minecraft/mods/extra.jar", "extra mod");
  g_autoptr (GHashTable) pinned = mesh_pack_export_components (optional_stage, &error);
  g_assert_no_error (error);
  g_assert_cmpstr (g_hash_table_lookup (pinned, "net.minecraftforge"), ==, "47.9.9");

  /* A manifest without libraries, loader, or arguments installs no ATLauncher patch. */
  g_autofree gchar *minimal_text = g_strdup_printf (
      "{\"version\": \"1.2\", \"minecraft\": \"1.20.1\", \"noConfigs\": true,"
      "\"mods\": [{\"client\": true, \"name\": \"plain\", \"type\": \"mods\", \"file\": \"plain.jar\", \"url\": \"%s\", \"download\": \"direct\"}]}",
      plain_uri);
  g_autoptr (JsonObject) minimal = object_from_string (minimal_text);
  const MeshAtlInstallOptions plain_options = { .pack = "Sky Factory 4", .version = "1.2", .manifest = minimal };
  g_autofree gchar *plain_stage = g_build_filename (root, "instance-plain", NULL);
  g_assert_true (run_atl (&plain_options, plain_stage, &error));
  g_assert_no_error (error);
  g_autoptr (GHashTable) without_patch = mesh_pack_export_components (plain_stage, &error);
  g_assert_no_error (error);
  g_assert_cmpuint (g_hash_table_size (without_patch), ==, 1);
  g_autofree gchar *missing_patch = g_build_filename (plain_stage, "patches", "org.gnome.gitlab.msduman.meshmc.atlauncher.pack.json", NULL);
  g_assert_false (g_file_test (missing_patch, G_FILE_TEST_EXISTS));

  json_object_unref (manifest);
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

static void
install_rejections (void)
{
  const struct
  {
    const gchar *mods;
    const gchar *loader;
    GIOErrorEnum error;
  } cases[] = {
    { "\"mods\": [{\"client\": true, \"name\": \"escape\", \"type\": \"mods\", \"file\": \"../escape.jar\","
      "\"url\": \"https://example.test/escape.jar\", \"download\": \"direct\"}]",
      NULL, G_IO_ERROR_INVALID_FILENAME },
    { "\"mods\": [{\"client\": true, \"name\": \"odd\", \"type\": \"wat\", \"file\": \"odd.jar\","
      "\"url\": \"https://example.test/odd.jar\", \"download\": \"direct\"}]",
      NULL, G_IO_ERROR_NOT_SUPPORTED },
    { "\"mods\": [{\"client\": true, \"name\": \"bird\", \"type\": \"mods\", \"file\": \"bird.jar\","
      "\"url\": \"https://example.test/bird.jar\", \"download\": \"carrier-pigeon\"}]",
      NULL, G_IO_ERROR_NOT_SUPPORTED },
    { "\"mods\": []", "\"loader\": {\"type\": \"liteloader\"},", G_IO_ERROR_NOT_SUPPORTED },
  };
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-atl-rejections-XXXXXX", &error);
  g_assert_no_error (error);
  for (guint i = 0; i < G_N_ELEMENTS (cases); ++i)
    {
      g_autofree gchar *text = g_strdup_printf ("{\"version\": \"1.2\", \"minecraft\": \"1.20.1\", \"noConfigs\": true, %s%s}",
                                                cases[i].loader ? cases[i].loader : "",
                                                cases[i].mods);
      g_autoptr (JsonObject) manifest = object_from_string (text);
      const MeshAtlInstallOptions options = { .pack = "Sky Factory 4", .version = "1.2", .manifest = manifest };
      g_autofree gchar *stage = g_strdup_printf ("%s/instance-%u", root, i);
      g_assert_false (run_atl (&options, stage, &error));
      g_assert_error (error, G_IO_ERROR, (gint) cases[i].error);
      g_clear_error (&error);
    }
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

static void
install_bad_checksum (void)
{
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-atl-checksum-XXXXXX", &error);
  g_assert_no_error (error);
  put (root, "fixture.jar", "unexpected content");
  g_autofree gchar *uri = file_uri (root, "fixture.jar");
  g_autofree gchar *text = g_strdup_printf (
      "{\"version\":\"1.2\",\"minecraft\":\"1.20.1\",\"noConfigs\":true,"
      "\"mods\":[{\"client\":true,\"name\":\"fixture\",\"type\":\"mods\","
      "\"file\":\"fixture.jar\",\"url\":\"%s\",\"download\":\"direct\","
      "\"md5\":\"d41d8cd98f00b204e9800998ecf8427e\"}]}",
      uri);
  g_autoptr (JsonObject) manifest = object_from_string (text);
  const MeshAtlInstallOptions options = { .pack = "Fixture", .version = "1.2", .manifest = manifest };
  g_autofree gchar *stage = g_build_filename (root, "instance", NULL);
  g_assert_false (run_atl (&options, stage, &error));
  g_assert_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA);
  g_clear_error (&error);
  g_autofree gchar *installed = g_build_filename (stage, ".minecraft", "mods", "fixture.jar", NULL);
  g_autofree gchar *config = g_build_filename (stage, "instance.cfg", NULL);
  g_assert_false (g_file_test (installed, G_FILE_TEST_EXISTS));
  g_assert_false (g_file_test (config, G_FILE_TEST_EXISTS));
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add_func ("/atl/index-parse", index_parse);
  g_test_add_func ("/atl/mod-directory", mod_directory);
  g_test_add_func ("/atl/manifest-errors", manifest_errors);
  g_test_add_func ("/atl/manifest-uri", manifest_uri);
  g_test_add_func ("/atl/install", install);
  g_test_add_func ("/atl/install-rejections", install_rejections);
  g_test_add_func ("/atl/install-bad-checksum", install_bad_checksum);
  return g_test_run ();
}
