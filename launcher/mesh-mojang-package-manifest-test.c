#include "mesh-mojang-package-manifest.h"

static MeshMojangPackage *
parse (const gchar *text)
{
  g_autoptr (GBytes) body = g_bytes_new_static (text, strlen (text));
  g_autoptr (GError) error = NULL;
  MeshMojangPackage *package = mesh_mojang_package_parse (body, &error);
  g_assert_no_error (error);
  g_assert_nonnull (package);
  return package;
}

#define EMPTY_SHA1 "da39a3ee5e6b4b0d3255bfef95601890afd80709"
#define SPACE_SHA1 "b858cb282617fb0956d960215c8e84d1ccf909c6"
#define FILE_RAW "{\"url\":\"https://example.invalid/raw\",\"sha1\":\"" EMPTY_SHA1 "\",\"size\":0}"
#define FILE_SPACE "{\"url\":\"https://example.invalid/space\",\"sha1\":\"" SPACE_SHA1 "\",\"size\":1}"

static void
parse_manifest (void)
{
  g_autoptr (MeshMojangPackage) package = parse (
      "{\"files\":{\"a/b.txt\":{\"type\":\"file\",\"downloads\":{\"raw\":" FILE_RAW "},\"executable\":true},"
      "\"a/b/c\":{\"type\":\"directory\"},\"a/b/c.txt\":{\"type\":\"link\",\"target\":\"../b.txt\"}}}");
  GHashTable *dirs = mesh_mojang_package_directories (package);
  GHashTable *files = mesh_mojang_package_files (package);
  GHashTable *links = mesh_mojang_package_links (package);
  g_assert_cmpuint (g_hash_table_size (dirs), ==, 4);
  g_assert_true (g_hash_table_contains (dirs, ""));
  g_assert_true (g_hash_table_contains (dirs, "a/b/c"));
  g_assert_cmpuint (g_hash_table_size (files), ==, 1);
  const MeshMojangPackageFile *file = g_hash_table_lookup (files, "a/b.txt");
  g_assert_true (file->executable);
  g_assert_cmpstr (file->sha1, ==, EMPTY_SHA1);
  g_assert_cmpuint (file->size, ==, 0);
  g_assert_cmpstr (g_hash_table_lookup (links, "a/b/c.txt"), ==, "../b.txt");
}

static void
parse_distribution (void)
{
  g_autofree gchar *path = g_build_filename (g_getenv ("MESH_MOJANG_TEST_DATA"), "1.8.0_202-x64.json", NULL);
  g_autoptr (GError) error = NULL;
  g_autoptr (MeshMojangPackage) package = mesh_mojang_package_read (path, &error);
  g_assert_no_error (error);
  const MeshMojangPackageFile *file = g_hash_table_lookup (mesh_mojang_package_files (package), "bin/java");
  g_assert_nonnull (file);
  g_assert_nonnull (file->lzma);
  g_assert_cmpuint (file->size, ==, 8464);
  g_assert_cmpstr (g_hash_table_lookup (mesh_mojang_package_links (package), "lib/amd64/server/libjsig.so"), ==, "../libjsig.so");

  g_autoptr (MeshMojangPackage) empty = mesh_mojang_package_new ();
  g_autoptr (MeshMojangUpdate) plan = mesh_mojang_update_plan (empty, package, &error);
  g_assert_no_error (error);
  gboolean selected = FALSE;
  for (guint i = 0; i < plan->downloads->len; ++i)
    {
      const MeshMojangPackageDownload *download = plan->downloads->pdata[i];
      if (g_str_equal (download->path, "bin/java"))
        {
          g_assert_cmpint (download->source->compression, ==, MESH_MOJANG_LZMA);
          g_assert_cmpuint (download->source->size, ==, 2088);
          g_assert_cmpstr (download->file->sha1, ==, file->sha1);
          g_assert_cmpstr (download->source->sha1, !=, file->sha1);
          selected = TRUE;
        }
    }
  g_assert_true (selected);
}

static void
inspect (gconstpointer data)
{
  gboolean symlink = GPOINTER_TO_INT (data);
  g_autofree gchar *path = g_build_filename (g_getenv ("MESH_MOJANG_TEST_DATA"), symlink ? "inspect" : "inspect_win", NULL);
  g_autoptr (GError) error = NULL;
  g_autoptr (MeshMojangPackage) package = mesh_mojang_package_inspect (path, NULL, &error);
  g_assert_no_error (error);
  g_assert_cmpuint (g_hash_table_size (mesh_mojang_package_directories (package)), ==, 3);
  GHashTable *files = mesh_mojang_package_files (package);
  g_assert_cmpuint (g_hash_table_size (files), ==, symlink ? 1 : 2);
  const MeshMojangPackageFile *file = g_hash_table_lookup (files, "a/b.txt");
  g_assert_cmpstr (file->sha1, ==, EMPTY_SHA1);
  g_assert_cmpuint (file->size, ==, 0);
  g_assert_cmpint (file->executable, ==, symlink);
  GHashTable *links = mesh_mojang_package_links (package);
  g_assert_cmpuint (g_hash_table_size (links), ==, symlink ? 1 : 0);
  if (symlink)
    g_assert_cmpstr (g_hash_table_lookup (links, "a/b/b.txt"), ==, "../b.txt");

  g_autoptr (GCancellable) cancelled = g_cancellable_new ();
  g_cancellable_cancel (cancelled);
  g_autoptr (MeshMojangPackage) ignored = mesh_mojang_package_inspect (path, cancelled, &error);
  g_assert_null (ignored);
  g_assert_error (error, G_IO_ERROR, G_IO_ERROR_CANCELLED);
}

static void
directory_order (void)
{
  g_autoptr (MeshMojangPackage) empty = mesh_mojang_package_new ();
  g_autoptr (MeshMojangPackage) package = parse ("{\"files\":{\"a/b/c/d/e\":{\"type\":\"directory\"}}}");
  g_autoptr (GError) error = NULL;
  g_autoptr (MeshMojangUpdate) create = mesh_mojang_update_plan (empty, package, &error);
  g_assert_no_error (error);
  g_autoptr (MeshMojangUpdate) remove = mesh_mojang_update_plan (package, empty, &error);
  g_assert_no_error (error);
  const gchar *dirs[] = { "", "a", "a/b", "a/b/c", "a/b/c/d", "a/b/c/d/e" };
  g_assert_cmpuint (create->create_directories->len, ==, G_N_ELEMENTS (dirs));
  g_assert_cmpuint (remove->remove_directories->len, ==, G_N_ELEMENTS (dirs));
  for (guint i = 0; i < G_N_ELEMENTS (dirs); ++i)
    {
      g_assert_cmpstr (create->create_directories->pdata[i], ==, dirs[i]);
      g_assert_cmpstr (remove->remove_directories->pdata[i], ==, dirs[G_N_ELEMENTS (dirs) - 1 - i]);
    }
}

static void
changed_entries (void)
{
  g_autoptr (MeshMojangPackage) old = parse (
      "{\"files\":{\"remove\":{\"type\":\"file\",\"downloads\":{\"raw\":" FILE_RAW "}},"
      "\"mode\":{\"type\":\"file\",\"downloads\":{\"raw\":" FILE_RAW "}},"
      "\"same\":{\"type\":\"file\",\"downloads\":{\"raw\":" FILE_RAW "}},"
      "\"replace\":{\"type\":\"file\",\"downloads\":{\"raw\":" FILE_RAW "}},"
      "\"link\":{\"type\":\"link\",\"target\":\"replace\"}}}");
  g_autoptr (MeshMojangPackage) next = parse (
      "{\"files\":{\"new\":{\"type\":\"file\",\"downloads\":{\"raw\":" FILE_RAW "}},"
      "\"mode\":{\"type\":\"file\",\"executable\":true,\"downloads\":{\"raw\":" FILE_RAW "}},"
      "\"same\":{\"type\":\"file\",\"downloads\":{\"raw\":" FILE_RAW "}},"
      "\"replace\":{\"type\":\"file\",\"downloads\":{\"raw\":" FILE_SPACE "}},"
      "\"link\":{\"type\":\"link\",\"target\":\"new\"}}}");
  g_autoptr (GError) error = NULL;
  g_autoptr (MeshMojangUpdate) plan = mesh_mojang_update_plan (old, next, &error);
  g_assert_no_error (error);
  g_clear_pointer (&next, mesh_mojang_package_free);
  g_assert_cmpuint (plan->deletes->len, ==, 3);
  g_assert_cmpstr (plan->deletes->pdata[0], ==, "link");
  g_assert_cmpstr (plan->deletes->pdata[1], ==, "remove");
  g_assert_cmpstr (plan->deletes->pdata[2], ==, "replace");
  g_assert_cmpuint (plan->downloads->len, ==, 2);
  const MeshMojangPackageDownload *replace = plan->downloads->pdata[1];
  g_assert_cmpstr (replace->path, ==, "replace");
  g_assert_cmpstr (replace->source->sha1, ==, SPACE_SHA1);
  g_assert_cmpuint (plan->executable_changes->len, ==, 1);
  const MeshMojangExecutableChange *change = plan->executable_changes->pdata[0];
  g_assert_cmpstr (change->path, ==, "mode");
  g_assert_true (change->executable);
  g_assert_cmpstr (g_hash_table_lookup (plan->links, "link"), ==, "new");
}

static void
reject_invalid (gconstpointer data)
{
  const gchar *text = data;
  g_autoptr (GBytes) bytes = g_bytes_new_static (text, strlen (text));
  g_autoptr (GError) error = NULL;
  g_autoptr (MeshMojangPackage) package = mesh_mojang_package_parse (bytes, &error);
  g_assert_null (package);
  g_assert_nonnull (error);
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add_func ("/mojang/manifest", parse_manifest);
  g_test_add_func ("/mojang/distribution", parse_distribution);
  g_test_add_data_func ("/mojang/inspect", GINT_TO_POINTER (FALSE), inspect);
#ifndef G_OS_WIN32
  g_test_add_data_func ("/mojang/inspect-symlinks", GINT_TO_POINTER (TRUE), inspect);
#endif
  g_test_add_func ("/mojang/directory-order", directory_order);
  g_test_add_func ("/mojang/changed-entries", changed_entries);
  g_test_add_data_func ("/mojang/reject-traversal", "{\"files\":{\"../a\":{\"type\":\"directory\"}}}", reject_invalid);
  g_test_add_data_func ("/mojang/reject-link-escape", "{\"files\":{\"a/x\":{\"type\":\"link\",\"target\":\"../../b\"}}}", reject_invalid);
  g_test_add_data_func ("/mojang/reject-path-alias", "{\"files\":{\"a/x\":{\"type\":\"directory\"},\"a/./x\":{\"type\":\"directory\"}}}", reject_invalid);
  g_test_add_data_func ("/mojang/reject-link-parent", "{\"files\":{\"a\":{\"type\":\"link\",\"target\":\"b\"},\"a/x\":{\"type\":\"directory\"}}}", reject_invalid);
  return g_test_run ();
}
