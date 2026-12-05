#include "mesh-zip.h"
#include "mesh-theme.h"

static const gchar theme_json[] = "{\"name\":\"Purple\",\"colors\":{\"Window\":\"#2b1f3a\"}}";
static const gchar index_theme[] = "[Icon Theme]\nName=Pixels\n";

static gchar *
test_directory (void)
{
  g_autoptr (GError) error = NULL;
  gchar *directory = g_dir_make_tmp ("mesh-theme-archive-XXXXXX", &error);
  g_assert_no_error (error);
  return directory;
}

static void
write_zip (const gchar *path, const gchar *const *names, const gchar *const *contents)
{
  guint count = g_strv_length ((gchar **) names);
  g_autofree MeshZipEntry *entries = g_new0 (MeshZipEntry, count);
  for (guint i = 0; i < count; ++i)
    {
      const gchar *value = contents ? contents[i] : "x";
      entries[i].name = names[i];
      entries[i].directory = g_str_has_suffix (names[i], "/");
      if (!entries[i].directory)
        entries[i].contents = g_bytes_new_static (value, strlen (value));
    }
  g_autoptr (GError) error = NULL;
  g_assert_true (mesh_zip_write (path, entries, count, NULL, NULL, NULL, &error));
  g_assert_no_error (error);
  for (guint i = 0; i < count; ++i)
    g_clear_pointer (&entries[i].contents, g_bytes_unref);
}

static void
inspect (void)
{
  const struct
  {
    const gchar *names[3];
    const gchar *id, *prefix;
    MeshThemeKind kind;
  } cases[] = {
    { { "theme.json", "themeStyle.css", NULL }, "archive", NULL, MESH_THEME_COLORS },
    { { "Purple/", "Purple/theme.json", NULL }, "Purple", "Purple/", MESH_THEME_COLORS },
    { { "pixels/index.theme", "pixels/scalable/news.svg", NULL }, "pixels", "pixels/", MESH_THEME_ICONS },
    { { "readme.txt", NULL }, NULL, NULL, 0 },
    { { "a/b/theme.json", NULL }, NULL, NULL, 0 },
    { { "a/theme.json", "b/theme.json", NULL }, NULL, NULL, 0 },
    { { ".x/theme.json", NULL }, NULL, NULL, 0 },
  };
  g_autofree gchar *directory = test_directory ();
  g_autofree gchar *zip = g_build_filename (directory, "archive.zip", NULL);
  for (guint i = 0; i < G_N_ELEMENTS (cases); ++i)
    {
      write_zip (zip, cases[i].names, NULL);
      g_autoptr (GError) error = NULL;
      g_autoptr (MeshThemeArchive) archive = mesh_theme_archive_inspect (zip, &error);
      if (cases[i].id)
        {
          g_assert_no_error (error);
          g_assert_nonnull (archive);
          g_assert_cmpstr (archive->id, ==, cases[i].id);
          g_assert_cmpstr (archive->prefix, ==, cases[i].prefix);
          g_assert_cmpint (archive->kind, ==, cases[i].kind);
        }
      else
        {
          g_assert_null (archive);
          g_assert_nonnull (error);
        }
    }
  g_assert_true (mesh_fs_remove (directory, NULL));
}

static void
install_icons (void)
{
  g_autofree gchar *directory = test_directory ();
  g_autofree gchar *zip = g_build_filename (directory, "pixels.zip", NULL);
  g_autofree gchar *themes = g_build_filename (directory, "iconthemes", NULL);
  g_autofree gchar *pixels = g_build_filename (themes, "pixels", NULL);
  g_autofree gchar *old = g_build_filename (pixels, "old.txt", NULL);
  g_autofree gchar *index = g_build_filename (pixels, "index.theme", NULL);
  g_autofree gchar *news = g_build_filename (pixels, "scalable", "news.svg", NULL);
  g_autofree gchar *export = g_build_filename (directory, "shared.zip", NULL);
  write_zip (zip, (const gchar *[]){ "pixels/index.theme", "pixels/scalable/news.svg", NULL },
             (const gchar *[]){ index_theme, "<svg/>" });
  g_autoptr (GError) error = NULL;
  g_assert_true (mesh_fs_ensure_directory (pixels, &error));
  g_assert_true (g_file_set_contents (old, "", 0, &error));
  g_autoptr (MeshThemeArchive) archive = mesh_theme_archive_inspect (zip, &error);
  g_assert_no_error (error);
  g_assert_nonnull (archive);
  g_assert_false (mesh_theme_archive_install (zip, archive, themes, FALSE, &error));
  g_assert_error (error, G_IO_ERROR, G_IO_ERROR_EXISTS);
  g_clear_error (&error);
  g_assert_true (mesh_theme_archive_install (zip, archive, themes, TRUE, &error));
  g_assert_false (g_file_test (old, G_FILE_TEST_EXISTS));
  g_assert_true (g_file_test (index, G_FILE_TEST_IS_REGULAR));
  g_assert_true (g_file_test (news, G_FILE_TEST_IS_REGULAR));
  g_autoptr (GDir) parent = g_dir_open (directory, 0, &error);
  const gchar *name;
  while ((name = g_dir_read_name (parent)))
    g_assert_false (g_str_has_prefix (name, ".theme-import-"));
  g_assert_true (mesh_theme_archive_export (pixels, export, &error));
  g_autoptr (MeshThemeArchive) roundtrip = mesh_theme_archive_inspect (export, &error);
  g_assert_no_error (error);
  g_assert_nonnull (roundtrip);
  g_assert_cmpint (roundtrip->kind, ==, MESH_THEME_ICONS);
  g_assert_cmpstr (roundtrip->id, ==, "pixels");
  g_assert_true (mesh_fs_remove (directory, NULL));
}

static void
install_colors (void)
{
  g_autofree gchar *directory = test_directory ();
  g_autofree gchar *zip = g_build_filename (directory, "Purple.zip", NULL);
  g_autofree gchar *themes = g_build_filename (directory, "themes", NULL);
  g_autofree gchar *good = g_build_filename (themes, "Purple", "theme.json", NULL);
  g_autofree gchar *bad = g_build_filename (themes, "broken", NULL);
  write_zip (zip, (const gchar *[]){ "theme.json", NULL }, (const gchar *[]){ theme_json });
  g_autoptr (GError) error = NULL;
  g_autoptr (MeshThemeArchive) archive = mesh_theme_archive_inspect (zip, &error);
  g_assert_no_error (error);
  g_assert_nonnull (archive);
  g_assert_true (mesh_theme_archive_install (zip, archive, themes, FALSE, &error));
  g_assert_true (g_file_test (good, G_FILE_TEST_IS_REGULAR));
  g_clear_pointer (&archive, mesh_theme_archive_free);
  write_zip (zip, (const gchar *[]){ "broken/theme.json", NULL }, (const gchar *[]){ "{ not json" });
  archive = mesh_theme_archive_inspect (zip, &error);
  g_assert_no_error (error);
  g_assert_nonnull (archive);
  g_assert_false (mesh_theme_archive_install (zip, archive, themes, FALSE, &error));
  g_assert_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA);
  g_assert_false (g_file_test (bad, G_FILE_TEST_EXISTS));
  g_assert_true (mesh_fs_remove (directory, NULL));
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add_func ("/theme-archive/inspect", inspect);
  g_test_add_func ("/theme-archive/install-icons", install_icons);
  g_test_add_func ("/theme-archive/install-colors", install_colors);
  return g_test_run ();
}
