#include "mesh-json.h"
#include "mesh-library.h"

static MeshLibrary *
read_library (const gchar *text)
{
  g_autoptr (GError) error = NULL;
  g_autoptr (GBytes) bytes = g_bytes_new_static (text, strlen (text));
  g_autoptr (JsonNode) node = mesh_json_parse (bytes, TRUE, &error);
  g_assert_no_error (error);
  MeshLibrary *library = mesh_library_read (json_node_get_object (node), NULL, &error);
  g_assert_no_error (error);
  g_assert_nonnull (library);
  return library;
}

static void
macos_rules (void)
{
  g_autoptr (MeshLibrary) arm = read_library ("{\"name\":\"org.lwjgl:lwjgl-natives-macos-arm64:3.4.3\","
                                              "\"rules\":[{\"action\":\"allow\",\"os\":{\"name\":\"osx-arm64\"}}]}");
  g_autoptr (MeshLibrary) intel = read_library ("{\"name\":\"org.lwjgl:lwjgl:3.4.3:natives-macos\","
                                                "\"rules\":[{\"action\":\"allow\",\"os\":{\"name\":\"osx\"}}]}");
  g_autoptr (MeshLibrary) generic = read_library ("{\"name\":\"org.lwjgl:lwjgl:3.4.3\","
                                                  "\"rules\":[{\"action\":\"allow\",\"os\":{\"name\":\"osx\"}}]}");
  g_assert_true (mesh_library_is_active (arm, MESH_OS_MACOS_ARM64));
  g_assert_false (mesh_library_is_active (arm, MESH_OS_MACOS));
  g_assert_true (mesh_library_is_active (intel, MESH_OS_MACOS));
  g_assert_false (mesh_library_is_active (intel, MESH_OS_MACOS_ARM64));
  g_assert_true (mesh_library_is_active (generic, MESH_OS_MACOS_ARM64));
}

static void
architecture_rules (void)
{
  const struct
  {
    const gchar *coordinate;
    MeshOpSys system;
  } native_jars[] = {
    { "org.lwjgl:lwjgl:3.4.3:natives-linux", MESH_OS_LINUX },
    { "org.lwjgl:lwjgl-natives-linux-arm64:3.4.3", MESH_OS_LINUX_ARM64 },
    { "org.lwjgl:lwjgl:3.4.3:natives-linux-arm32", MESH_OS_LINUX_ARM32 },
    { "org.lwjgl:lwjgl:3.4.3:natives-linux-riscv64", MESH_OS_LINUX_RISCV64 },
    { "org.lwjgl:lwjgl:3.4.3:natives-windows", MESH_OS_WINDOWS },
    { "org.lwjgl:lwjgl:3.4.3:natives-windows-x86", MESH_OS_WINDOWS_X86 },
    { "org.lwjgl:lwjgl:3.4.3:natives-windows-arm64", MESH_OS_WINDOWS_ARM64 },
    { "org.lwjgl:lwjgl:3.4.3:natives-macos", MESH_OS_MACOS },
    { "org.lwjgl:lwjgl:3.4.3:natives-macos-arm64", MESH_OS_MACOS_ARM64 },
    { "io.netty:netty-transport-native-kqueue:4.2.16.Final:osx-aarch_64", MESH_OS_MACOS_ARM64 },
  };
  for (guint i = 0; i < G_N_ELEMENTS (native_jars); ++i)
    {
      g_autofree gchar *text = g_strdup_printf ("{\"name\":\"%s\"}", native_jars[i].coordinate);
      g_autoptr (MeshLibrary) library = read_library (text);
      for (guint j = 0; j < G_N_ELEMENTS (native_jars); ++j)
        g_assert_cmpint (mesh_library_is_active (library, native_jars[j].system), ==, native_jars[i].system == native_jars[j].system);
    }
  g_assert_cmpint (mesh_architecture_from_string ("aarch64"), ==, MESH_ARCH_ARM64);
  g_assert_cmpint (mesh_os_for_architecture (MESH_OS_LINUX, MESH_ARCH_ARM64), ==, MESH_OS_LINUX_ARM64);
  g_assert_cmpint (mesh_os_for_architecture (MESH_OS_WINDOWS, MESH_ARCH_X86), ==, MESH_OS_WINDOWS_X86);
  g_assert_cmpint (mesh_os_from_string ("linux-unknown"), ==, MESH_OS_OTHER);
  g_autoptr (MeshLibrary) restricted = read_library (
      "{\"name\":\"test:generic:1\",\"rules\":[{\"action\":\"allow\",\"os\":{\"name\":\"linux\"}},"
      "{\"action\":\"disallow\",\"os\":{\"arch\":\"arm64\"}},{\"action\":\"allow\",\"os\":{\"name\":\"linux-arm64\",\"arch\":\"aarch64\"}}]}");
  g_assert_true (mesh_library_is_active (restricted, MESH_OS_LINUX));
  g_assert_true (mesh_library_is_active (restricted, MESH_OS_LINUX_ARM64));
  g_assert_false (mesh_library_is_active (restricted, MESH_OS_MACOS_ARM64));
  g_autoptr (MeshLibrary) arch_only = read_library (
      "{\"name\":\"test:arch:1\",\"rules\":[{\"action\":\"allow\",\"os\":{\"arch\":\"x86\"}}]}");
  g_assert_true (mesh_library_is_active (arch_only, MESH_OS_WINDOWS_X86));
  g_assert_false (mesh_library_is_active (arch_only, MESH_OS_WINDOWS));
}

static void
legacy_files (void)
{
  g_autoptr (MeshLibrary) legacy = read_library ("{\"name\":\"test.package:testname:testversion\",\"url\":\"https://example.invalid/repository\"}");
  g_autoptr (GPtrArray) files = mesh_library_files (legacy, MESH_OS_LINUX, NULL, NULL);
  g_assert_cmpuint (files->len, ==, 1);
  MeshLibraryFile *jar = files->pdata[0];
  g_assert_cmpstr (jar->repository_path, ==, "test/package/testname/testversion/testname-testversion.jar");
  g_assert_cmpstr (jar->uri, ==, "https://example.invalid/repository/test/package/testname/testversion/testname-testversion.jar");
  g_assert_cmpint (jar->size, ==, -1);

  g_autoptr (MeshLibrary) local = read_library ("{\"name\":\"test.package:testname:testversion\","
                                                "\"natives\":{\"linux\":\"linux-${arch}\"},\"MMC-hint\":\"local\",\"MMC-displayname\":\"Test native\"}");
  g_autoptr (GPtrArray) local_files = mesh_library_files (local, MESH_OS_LINUX, NULL, "local");
  g_assert_cmpuint (local_files->len, ==, 2);
  for (guint i = 0; i < local_files->len; ++i)
    {
      MeshLibraryFile *native = local_files->pdata[i];
      const guint bits = i == 0 ? 32 : 64;
      g_autofree gchar *basename = g_strdup_printf ("testname-testversion-linux-%u.jar", bits);
      g_autofree gchar *suffix = g_build_filename ("local", basename, NULL);
      g_assert_cmpuint (native->architecture_bits, ==, bits);
      g_assert_true (g_str_has_suffix (native->path, suffix));
      g_assert_null (native->uri);
    }
  g_autofree gchar *name = mesh_library_display_name (local, MESH_OS_LINUX);
  g_assert_cmpstr (name, ==, "Test native");
  g_autoptr (GPtrArray) other = mesh_library_files (local, MESH_OS_WINDOWS, NULL, NULL);
  g_assert_cmpuint (other->len, ==, 0);
  g_autoptr (GPtrArray) wrong_arch = mesh_library_files (local, MESH_OS_LINUX_ARM64, NULL, NULL);
  g_assert_cmpuint (wrong_arch->len, ==, 0);

  g_autoptr (MeshLibrary) legacy_arm = read_library (
      "{\"name\":\"test:legacy:1\",\"natives\":{\"linux\":\"natives-linux\"},\"downloads\":{\"classifiers\":{"
      "\"natives-linux-arm64\":{\"url\":\"https://example.invalid/arm64.jar\",\"sha1\":\"\",\"size\":1}}}}");
  g_autoptr (GPtrArray) arm_files = mesh_library_files (legacy_arm, MESH_OS_LINUX_ARM64, NULL, NULL);
  g_assert_cmpuint (arm_files->len, ==, 1);
  const MeshLibraryFile *arm_file = arm_files->pdata[0];
  g_assert_cmpstr (arm_file->uri, ==, "https://example.invalid/arm64.jar");
}

static void
mojang_natives (void)
{
  g_autofree gchar *path = g_build_filename (g_getenv ("MESHMC_MINECRAFT_TEST_DATA"), "lib-native-arch.json", NULL);
  g_autoptr (GError) error = NULL;
  g_autoptr (JsonNode) node = mesh_json_read (path, TRUE, &error);
  g_assert_no_error (error);
  g_autoptr (MeshLibrary) library = mesh_library_read (json_node_get_object (node), NULL, &error);
  g_assert_no_error (error);
  g_assert_true (mesh_library_is_native (library));
  g_assert_false (mesh_library_is_active (library, MESH_OS_LINUX));
  const GPtrArray *excludes = mesh_library_extract_excludes (library);
  g_assert_cmpuint (excludes->len, ==, 1);
  g_assert_cmpstr (excludes->pdata[0], ==, "META-INF/");

  g_autoptr (GPtrArray) files = mesh_library_files (library, MESH_OS_WINDOWS, NULL, NULL);
  g_assert_cmpuint (files->len, ==, 2);
  MeshLibraryFile *file32 = files->pdata[0];
  MeshLibraryFile *file64 = files->pdata[1];
  g_assert_cmpstr (file32->uri, ==, "https://libraries.minecraft.net/tv/twitch/twitch-platform/5.16/twitch-platform-5.16-natives-windows-32.jar");
  g_assert_cmpstr (file64->sha1, ==, "39d0c3d363735b4785598e0e7fbf8297c706a9f9");
  g_assert_cmpint (file64->size, ==, 463390);
}

#ifdef MESH_MINECRAFT_HTTP
static void
native_download_selection (void)
{
  g_autoptr (MeshLibrary) library = read_library (
      "{\"name\":\"test:native:1\",\"natives\":{\"linux\":\"natives-linux-${arch}\"},\"downloads\":{\"classifiers\":{"
      "\"natives-linux-64\":{\"url\":\"https://example.invalid/native-64.jar\",\"sha1\":\"\",\"size\":1}}}}");
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-native-downloads-XXXXXX", &error);
  g_assert_no_error (error);
  g_autoptr (SoupSession) session = soup_session_new ();
  g_autoptr (GPtrArray) downloads = g_ptr_array_new_with_free_func (g_object_unref);
  g_autoptr (GPtrArray) missing = g_ptr_array_new_with_free_func (g_free);

  mesh_library_queue_downloads (library, MESH_OS_LINUX_X86, 32, root, NULL, session, NULL, downloads, missing);
  g_assert_cmpuint (downloads->len, ==, 0);
  g_assert_cmpuint (missing->len, ==, 1);
  g_assert_true (g_str_has_suffix (missing->pdata[0], "native-1-natives-linux-32.jar"));
  g_ptr_array_set_size (missing, 0);

  mesh_library_queue_downloads (library, MESH_OS_LINUX, 64, root, NULL, session, NULL, downloads, missing);
  g_assert_cmpuint (downloads->len, ==, 1);
  g_assert_cmpuint (missing->len, ==, 0);
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

typedef struct
{
  GMainLoop *loop;
  MeshNetResponse *response;
  GError *error;
} DownloadResult;

static void
download_finished (GObject *source, GAsyncResult *result, gpointer data)
{
  DownloadResult *download = data;
  download->response = mesh_net_action_run_finish (MESH_NET_ACTION (source), result, &download->error);
  g_main_loop_quit (download->loop);
}

static void
validated_download (void)
{
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-library-download-XXXXXX", &error);
  g_assert_no_error (error);
  g_autofree gchar *source = g_build_filename (root, "source.jar", NULL);
  g_autoptr (GBytes) payload = g_bytes_new_static ("jar", 3);
  g_assert_true (mesh_fs_write (source, payload, &error));
  g_assert_no_error (error);
  g_autofree gchar *uri = g_filename_to_uri (source, NULL, &error);
  g_assert_no_error (error);
  g_autofree gchar *sha1 = g_compute_checksum_for_bytes (G_CHECKSUM_SHA1, payload);
  g_autoptr (SoupSession) session = soup_session_new ();
  g_autoptr (GMainLoop) loop = g_main_loop_new (NULL, FALSE);
  g_autofree gchar *libraries = g_build_filename (root, "libraries", NULL);
  g_autofree gchar *index = g_build_filename (root, "cache.json", NULL);
  g_autoptr (MeshHttpCache) cache = mesh_http_cache_new (index);
  mesh_http_cache_add_base (cache, "libraries", libraries);
  g_autoptr (GPtrArray) actions = g_ptr_array_new_with_free_func (g_object_unref);
  g_autoptr (GPtrArray) missing = g_ptr_array_new_with_free_func (g_free);

  g_autoptr (MeshLibrary) local = read_library ("{\"name\":\"test:artifact:1\",\"MMC-hint\":\"local\"}");
  mesh_library_queue_downloads (local, MESH_OS_LINUX, 64, NULL, root, session, cache, actions, missing);
  g_assert_cmpuint (actions->len, ==, 0);
  g_assert_cmpuint (missing->len, ==, 1);
  g_autofree gchar *local_path = g_build_filename (root, "artifact-1.jar", NULL);
  g_assert_cmpstr (missing->pdata[0], ==, local_path);

  g_autofree gchar *destination = g_build_filename (libraries, "test", "artifact", "1", "artifact-1.jar", NULL);
  const struct
  {
    const gchar *digest;
    guint size;
    gboolean valid;
  } cases[] = {
    { "", 4, FALSE },
    { "0000000000000000000000000000000000000000", 3, FALSE },
    { sha1, 2, FALSE },
    { sha1, 4, TRUE },
  };
  for (guint i = 0; i < G_N_ELEMENTS (cases); ++i)
    {
      g_autofree gchar *json = g_strdup_printf (
          "{\"name\":\"test:artifact:1\",\"downloads\":{\"artifact\":{\"url\":\"%s\",\"sha1\":\"%s\",\"size\":%u}}}",
          uri, cases[i].digest, cases[i].size);
      g_autoptr (MeshLibrary) library = read_library (json);
      mesh_library_queue_downloads (library, MESH_OS_LINUX, 64, NULL, NULL, session, cache, actions, missing);
      g_assert_cmpuint (actions->len, ==, 1);
      DownloadResult result = { .loop = loop };
      mesh_net_action_run_async (actions->pdata[0], NULL, NULL, NULL, download_finished, &result);
      g_main_loop_run (loop);
      if (!cases[i].valid)
        {
          g_assert_error (result.error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA);
          g_assert_null (result.response);
          g_assert_false (g_file_test (destination, G_FILE_TEST_EXISTS));
        }
      else
        {
          g_assert_no_error (result.error);
          g_assert_nonnull (result.response);
          g_autoptr (GBytes) written = mesh_fs_read (destination, &error);
          g_assert_no_error (error);
          g_assert_true (g_bytes_equal (written, payload));
        }
      g_clear_error (&result.error);
      g_clear_pointer (&result.response, mesh_net_response_free);
      g_ptr_array_set_size (actions, 0);
      if (cases[i].valid)
        {
          mesh_library_queue_downloads (library, MESH_OS_LINUX, 64, NULL, NULL, session, cache, actions, missing);
          g_assert_cmpuint (actions->len, ==, 0);
        }
    }
  g_clear_object (&cache);
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}
#endif

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add_func ("/library/macos-rules", macos_rules);
  g_test_add_func ("/library/architecture-rules", architecture_rules);
  g_test_add_func ("/library/legacy-files", legacy_files);
  g_test_add_func ("/library/mojang-natives", mojang_natives);
#ifdef MESH_MINECRAFT_HTTP
  g_test_add_func ("/library/native-download-selection", native_download_selection);
  g_test_add_func ("/library/validated-download", validated_download);
#endif
  return g_test_run ();
}
