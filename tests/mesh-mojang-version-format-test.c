#include "mesh-launch-profile.h"
#include "mesh-mojang-version-format.h"
#include "mesh-onesix-version-format.h"
#include "mesh-profile-utils.h"
#include "mesh-version-filter-data.h"

static void
round_trip (gconstpointer data)
{
  g_autofree gchar *path = g_build_filename (g_getenv ("MESHMC_MINECRAFT_TEST_DATA"), data, NULL);
  g_autoptr (GError) error = NULL;
  g_autoptr (JsonNode) input = mesh_json_read (path, TRUE, &error);
  g_assert_no_error (error);
  g_autoptr (MeshVersionFile) version = mesh_mojang_version_read (input, &error);
  g_assert_no_error (error);
  g_assert_nonnull (version);
  g_assert_cmpstr (mesh_version_file_string (version, "uid"), ==, "net.minecraft");
  g_assert_cmpstr (mesh_version_file_string (version, "version"), ==, "1.9");
  g_assert_cmpstr (mesh_mojang_asset_index_id (mesh_version_file_asset_index (version)), ==, "1.9");
  g_assert_nonnull (mesh_version_file_main_jar (version));
  g_autoptr (JsonNode) output = mesh_mojang_version_write (version);
  g_assert_true (json_node_equal (input, output));
}

static MeshVersionFile *
read_patch (const gchar *text)
{
  g_autoptr (GError) error = NULL;
  g_autoptr (GBytes) bytes = g_bytes_new_static (text, strlen (text));
  g_autoptr (JsonNode) node = mesh_json_parse (bytes, TRUE, &error);
  g_assert_no_error (error);
  MeshVersionFile *patch = mesh_onesix_version_read (json_node_get_object (node), FALSE, &error);
  g_assert_no_error (error);
  g_assert_nonnull (patch);
  return patch;
}

static void
merge_profile (void)
{
  g_autoptr (MeshVersionFile) base = read_patch (
      "{\"uid\":\"net.minecraft\",\"version\":\"test\",\"type\":\"snapshot\",\"assets\":\"legacy\","
      "\"mainClass\":\"Main\",\"processArguments\":\"legacy\","
      "\"mainJar\":{\"name\":\"com.mojang:minecraft:test:client\"},"
      "\"libraries\":[{\"name\":\"test:library:1\"},{\"name\":\"test:native:1\",\"natives\":{\"linux\":\"native-${arch}\"}}],"
      "\"+traits\":[\"base-trait\"],\"+tweakers\":[\"first\",\"second\"]}");
  g_autoptr (MeshVersionFile) mod = read_patch (
      "{\"uid\":\"test.mod\",\"version\":\"mod-version\",\"type\":\"release\",\"assets\":\"other\","
      "\"mainClass\":\"ModMain\",\"+tweakers\":[\"first\",\"last\"],"
      "\"+libraries\":[{\"name\":\"test:library:2\"}],"
      "\"mavenFiles\":[{\"name\":\"test:file:1\"},{\"name\":\"test:file:2\"}],"
      "\"mods\":[{\"name\":\"test:mod-one:1\"},{\"name\":\"test:mod-two:1\"}]}");
  g_autoptr (MeshLaunchProfile) profile = mesh_launch_profile_new (MESH_OS_LINUX);
  mesh_launch_profile_apply (profile, base);
  mesh_launch_profile_apply (profile, mod);
  g_clear_pointer (&base, mesh_version_file_unref);
  g_clear_pointer (&mod, mesh_version_file_unref);

  g_assert_cmpstr (mesh_launch_profile_string (profile, "version"), ==, "test");
  g_assert_cmpstr (mesh_launch_profile_string (profile, "type"), ==, "snapshot");
  g_assert_cmpstr (mesh_launch_profile_string (profile, "mainClass"), ==, "ModMain");
  g_assert_cmpstr (mesh_launch_profile_string (profile, "minecraftArguments"), ==, " ${auth_player_name} ${auth_session}");
  g_assert_cmpstr (mesh_mojang_asset_index_id (mesh_launch_profile_assets (profile)), ==, "legacy");
  g_assert_true (mesh_launch_profile_has_trait (profile, "base-trait"));
  g_assert_cmpuint (mesh_launch_profile_libraries (profile, MESH_VERSION_MAVEN_FILES)->len, ==, 2);
  g_assert_cmpuint (mesh_launch_profile_libraries (profile, MESH_VERSION_MODS)->len, ==, 2);
  const GPtrArray *tweakers = mesh_launch_profile_tweakers (profile);
  g_assert_cmpuint (tweakers->len, ==, 3);
  g_assert_cmpstr (tweakers->pdata[0], ==, "second");
  g_assert_cmpstr (tweakers->pdata[1], ==, "first");
  g_assert_cmpstr (tweakers->pdata[2], ==, "last");

  g_autoptr (GPtrArray) jars = g_ptr_array_new_with_free_func (g_free);
  g_autoptr (GPtrArray) natives = g_ptr_array_new_with_free_func (g_free);
  mesh_launch_profile_collect_classpath (profile, 64, "libraries", NULL, NULL, jars, natives);
  g_assert_cmpuint (jars->len, ==, 2);
  g_autofree gchar *library = g_build_filename ("libraries", "test", "library", "2", "library-2.jar", NULL);
  g_autofree gchar *main_jar = g_build_filename ("libraries", "com", "mojang", "minecraft", "test", "minecraft-test-client.jar", NULL);
  g_assert_true (g_str_has_suffix (jars->pdata[0], library));
  g_assert_true (g_str_has_suffix (jars->pdata[1], main_jar));
  g_assert_cmpuint (natives->len, ==, 1);
  g_autofree gchar *native = g_build_filename ("libraries", "test", "native", "1", "native-1-native-64.jar", NULL);
  g_assert_true (g_str_has_suffix (natives->pdata[0], native));

  mesh_launch_profile_clear (profile);
  mesh_launch_profile_collect_classpath (profile, 64, "libraries", NULL, NULL, jars, natives);
  g_assert_cmpuint (jars->len, ==, 0);
  g_assert_cmpuint (natives->len, ==, 0);
  g_assert_cmpuint (mesh_launch_profile_libraries (profile, MESH_VERSION_MODS)->len, ==, 0);
}

static void
native_launch_profile (void)
{
  g_autoptr (MeshVersionFile) patch = read_patch (
      "{\"uid\":\"org.lwjgl3\",\"version\":\"3.4.3\",\"libraries\":["
      "{\"name\":\"org.lwjgl:lwjgl:3.4.3\"},"
      "{\"name\":\"org.lwjgl:lwjgl-natives-linux:3.4.3\",\"rules\":[{\"action\":\"allow\",\"os\":{\"name\":\"linux\"}}]},"
      "{\"name\":\"org.lwjgl:lwjgl-natives-linux-arm64:3.4.3-lwjgl.1\",\"rules\":[{\"action\":\"allow\",\"os\":{\"name\":\"linux-arm64\"}}],"
      "\"downloads\":{\"artifact\":{\"sha1\":\"101c753b129dbdeed565798d259b2b9544ef3878\",\"size\":126343,"
      "\"url\":\"https://build.lwjgl.org/release/3.4.3/bin/lwjgl/lwjgl-natives-linux-arm64.jar\"}}},"
      "{\"name\":\"io.netty:netty-transport-native-epoll:4.2.16.Final:linux-aarch_64\","
      "\"rules\":[{\"action\":\"allow\",\"os\":{\"name\":\"linux\"}}]},"
      "{\"name\":\"io.netty:netty-transport-native-epoll:4.2.16.Final:linux-x86_64\","
      "\"rules\":[{\"action\":\"allow\",\"os\":{\"name\":\"linux\"}}]}]}");
  const MeshOpSys platforms[] = { MESH_OS_LINUX_ARM64, MESH_OS_LINUX };
  for (guint i = 0; i < G_N_ELEMENTS (platforms); ++i)
    {
      gboolean arm = platforms[i] == MESH_OS_LINUX_ARM64;
      g_autoptr (MeshLaunchProfile) profile = mesh_launch_profile_new (platforms[i]);
      mesh_launch_profile_apply (profile, patch);
      g_autoptr (GPtrArray) jars = g_ptr_array_new_with_free_func (g_free);
      g_autoptr (GPtrArray) natives = g_ptr_array_new_with_free_func (g_free);
      mesh_launch_profile_collect_classpath (profile, 64, "libraries", NULL, NULL, jars, natives);
      g_assert_cmpuint (jars->len, ==, 3);
      g_assert_cmpuint (natives->len, ==, 0);
      g_assert_true (g_str_has_suffix (jars->pdata[0], "lwjgl-3.4.3.jar"));
      g_assert_true (g_str_has_suffix (jars->pdata[1], arm ? "lwjgl-natives-linux-arm64-3.4.3-lwjgl.1.jar" : "lwjgl-natives-linux-3.4.3.jar"));
      g_assert_true (g_str_has_suffix (jars->pdata[2], arm ? "-linux-aarch_64.jar" : "-linux-x86_64.jar"));
      const GPtrArray *libraries = mesh_launch_profile_libraries (profile, MESH_VERSION_LIBRARIES);
      g_autoptr (GPtrArray) files = mesh_library_files (libraries->pdata[1], platforms[i], "libraries", NULL);
      g_assert_cmpuint (files->len, ==, 1);
      const MeshLibraryFile *file = files->pdata[0];
      g_assert_cmpstr (file->path, ==, jars->pdata[1]);
      if (arm)
        {
          g_assert_cmpstr (file->uri, ==, "https://build.lwjgl.org/release/3.4.3/bin/lwjgl/lwjgl-natives-linux-arm64.jar");
          g_assert_cmpstr (file->sha1, ==, "101c753b129dbdeed565798d259b2b9544ef3878");
          g_assert_cmpint (file->size, ==, 126343);
        }
    }
}

static void
local_component_files (void)
{
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-component-files-XXXXXX", &error);
  g_assert_no_error (error);

  g_autofree gchar *order_path = g_build_filename (root, "order.json", NULL);
  const gchar *const order[] = { "net.minecraft", "org.lwjgl", "net.fabricmc.fabric-loader", NULL };
  g_assert_true (mesh_profile_write_order (order_path, order, &error));
  g_assert_no_error (error);
  g_auto (GStrv) actual = mesh_profile_read_order (order_path, &error);
  g_assert_no_error (error);
  g_assert_true (g_strv_equal ((const gchar *const *) actual, order));

  g_autofree gchar *json_path = g_build_filename (root, "patch.json", NULL);
  g_autofree gchar *legacy_path = g_build_filename (root, "patch.bin", NULL);
  g_autoptr (MeshVersionFile) original = read_patch (
      "{\"order\":5,\"uid\":\"net.minecraft\",\"version\":\"1.5.2\","
      "\"libraries\":[{\"name\":\"org.lwjgl.lwjgl:lwjgl:2.0\"},{\"name\":\"com.example:keep:1\"}]}");
  g_autoptr (MeshVersionFile) filtered = mesh_profile_without_lwjgl (original, &error);
  g_assert_no_error (error);
  g_assert_cmpuint (mesh_version_file_libraries (original, MESH_VERSION_LIBRARIES)->len, ==, 2);
  g_assert_cmpuint (mesh_version_file_libraries (filtered, MESH_VERSION_LIBRARIES)->len, ==, 1);
  g_assert_true (mesh_profile_write_patch (json_path, filtered, &error));
  g_assert_no_error (error);
  g_autoptr (MeshVersionFile) from_text = mesh_profile_read_patch (json_path, TRUE, TRUE, &error);
  g_assert_no_error (error);
  g_assert_cmpuint (mesh_version_file_warnings (from_text)->len, ==, 0);
  g_autoptr (JsonNode) node = mesh_onesix_version_write (from_text);
  g_autoptr (GBytes) binary = mesh_json_to_binary (node, &error);
  g_assert_no_error (error);
  g_assert_true (mesh_fs_write (legacy_path, binary, &error));
  g_assert_no_error (error);
  g_autoptr (MeshVersionFile) from_binary = mesh_profile_read_patch (legacy_path, FALSE, TRUE, &error);
  g_assert_no_error (error);
  g_assert_cmpstr (mesh_version_file_string (from_binary, "version"), ==, "1.5.2");
  MeshLibrary *library = mesh_version_file_libraries (from_binary, MESH_VERSION_LIBRARIES)->pdata[0];
  g_assert_cmpstr (mesh_gradle_specifier_artifact (mesh_library_coordinate (library)), ==, "keep");

  gsize count = 0;
  const MeshFmlLibrary *fml = mesh_minecraft_fml_libraries ("1.5.2", &count);
  g_assert_cmpuint (count, ==, 6);
  g_assert_cmpstr (fml[4].filename, ==, "deobfuscation_data_1.5.2.zip");
  g_assert_false (mesh_minecraft_uses_forge_installer ("1.5.2"));
  g_assert_true (mesh_minecraft_uses_forge_installer ("1.6.4"));
  g_autoptr (GDateTime) quick_play = mesh_minecraft_version_date (MESH_MINECRAFT_QUICK_PLAY);
  g_assert_cmpint (g_date_time_get_year (quick_play), ==, 2023);
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add_data_func ("/mojang/simple-round-trip", "1.9-simple.json", round_trip);
  g_test_add_data_func ("/mojang/full-round-trip", "1.9.json", round_trip);
  g_test_add_func ("/mojang/merge-launch-profile", merge_profile);
  g_test_add_func ("/mojang/native-launch-profile", native_launch_profile);
  g_test_add_func ("/mojang/local-component-files", local_component_files);
  return g_test_run ();
}
