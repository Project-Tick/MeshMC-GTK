#include "mesh-file-system.h"
#include "mesh-icon-engine.h"
#include "mesh-icon-list.h"

static void
catalog (void)
{
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-icons-XXXXXX", &error);
  g_assert_no_error (error);
  g_autofree gchar *directory = g_build_filename (root, "icons", NULL);
  g_autofree gchar *image = g_build_filename (root, "downloaded", NULL);
  g_autoptr (GdkPixbuf) original = gdk_pixbuf_new (GDK_COLORSPACE_RGB, TRUE, 8, 640, 320);
  gdk_pixbuf_fill (original, 0xcc0044ff);
  g_assert_true (gdk_pixbuf_save (original, image, "png", &error, NULL));
  g_assert_no_error (error);

  g_autoptr (MeshIconList) list = mesh_icon_list_new (NULL, directory, NULL, NULL, NULL, &error);
  g_assert_no_error (error);
  g_autoptr (MeshIcon) builtin = mesh_icon_list_find (list, "chicken_legacy");
  g_assert_nonnull (builtin);
  g_assert_true (mesh_icon_is_builtin (builtin));
  g_autoptr (GdkPaintable) builtin_pixels = mesh_icon_list_lookup (list, "chicken_legacy", 64, 1);
  g_assert_nonnull (builtin_pixels);

  g_assert_true (mesh_icon_list_install (list, image, "chicken_legacy", &error));
  g_assert_no_error (error);
  g_assert_true (mesh_icon_list_has_file (list, "chicken_legacy"));
  mesh_icon_list_set_default (list, "chicken_legacy");
  g_autoptr (GdkPaintable) custom = mesh_icon_list_lookup (list, "default", 128, 2);
  g_assert_true (MESH_IS_FILE_ICON (custom));
  g_autoptr (GdkPixbuf) capped = mesh_file_icon_pixels (MESH_FILE_ICON (custom), 128, 128);
  g_assert_nonnull (capped);
  g_assert_cmpint (gdk_pixbuf_get_width (capped), ==, 512);
  g_assert_cmpint (gdk_pixbuf_get_height (capped), ==, 256);

  g_assert_true (mesh_icon_list_rename (list, "chicken_legacy", "renamed", &error));
  g_assert_no_error (error);
  g_assert_cmpstr (mesh_icon_list_default_key (list), ==, "renamed");
  g_assert_false (mesh_icon_list_has_file (list, "chicken_legacy"));
  g_assert_true (mesh_icon_list_delete (list, "renamed", &error));
  g_assert_no_error (error);
  g_assert_cmpstr (mesh_icon_list_default_key (list), ==, "logo");
  g_autofree gchar *first = mesh_icon_list_install_unique (list, image, "curseforge-876781", &error);
  g_assert_no_error (error);
  g_assert_cmpstr (first, ==, "curseforge-876781");
  g_autofree gchar *same = mesh_icon_list_install_unique (list, image, first, &error);
  g_assert_no_error (error);
  g_assert_cmpstr (same, ==, first);
  gdk_pixbuf_fill (original, 0x33aaccff);
  g_assert_true (gdk_pixbuf_save (original, image, "png", &error, NULL));
  g_autofree gchar *different = mesh_icon_list_install_unique (list, image, first, &error);
  g_assert_no_error (error);
  g_assert_cmpstr (different, ==, "curseforge-876781_2");
  g_autofree gchar *same_again = mesh_icon_list_install_unique (list, image, first, &error);
  g_assert_no_error (error);
  g_assert_cmpstr (same_again, ==, different);
  g_assert_true (mesh_icon_list_has_file (list, first));
  mesh_icon_list_stop_watching (list);
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

static void
write_icon (const gchar *directory, const gchar *name, guint32 color)
{
  g_autoptr (GError) error = NULL;
  g_assert_true (mesh_fs_ensure_directory (directory, &error));
  g_autofree gchar *path = g_build_filename (directory, name, NULL);
  g_autoptr (GdkPixbuf) image = gdk_pixbuf_new (GDK_COLORSPACE_RGB, TRUE, 8, 16, 16);
  gdk_pixbuf_fill (image, color);
  g_assert_true (gdk_pixbuf_save (image, path, "png", &error, NULL));
  g_assert_no_error (error);
}

static void
assert_icon_color (GdkPaintable *paintable, guint32 expected)
{
  g_assert_true (MESH_IS_FILE_ICON (paintable));
  g_autoptr (GdkPixbuf) pixels = mesh_file_icon_pixels (MESH_FILE_ICON (paintable), 16, 16);
  g_assert_nonnull (pixels);
  g_assert_true (gdk_pixbuf_get_has_alpha (pixels));
  const guint8 *rgba = gdk_pixbuf_read_pixels (pixels);
  guint32 actual = ((guint32) rgba[0] << 24) | ((guint32) rgba[1] << 16) | ((guint32) rgba[2] << 8) | rgba[3];
  g_assert_cmphex (actual, ==, expected);
}

static void
embedded_icon_precedence (void)
{
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-embedded-icon-XXXXXX", &error);
  g_assert_no_error (error);
  g_autofree gchar *icons = g_build_filename (root, "icons", NULL);
  g_autofree gchar *instance = g_build_filename (root, "instance", NULL);
  write_icon (icons, "pack.png", 0xcc0000ff);
  write_icon (instance, "pack.PNG", 0x00cc00ff);
  g_autoptr (MeshIconList) list = mesh_icon_list_new (NULL, icons, NULL, NULL, NULL, &error);
  g_assert_no_error (error);
  g_autoptr (GdkPaintable) embedded = mesh_icon_list_lookup_local (list, "pack", instance, 16, 1);
  assert_icon_color (embedded, 0x00cc00ff);
  g_autofree gchar *path = g_build_filename (instance, "pack.PNG", NULL);
  g_assert_true (mesh_fs_remove (path, &error));
  g_assert_no_error (error);
  g_autoptr (GdkPaintable) fallback = mesh_icon_list_lookup_local (list, "pack", instance, 16, 1);
  assert_icon_color (fallback, 0xcc0000ff);
  mesh_icon_list_stop_watching (list);
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

static void
icons_directory_switch (void)
{
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-icons-switch-XXXXXX", &error);
  g_assert_no_error (error);
  g_autofree gchar *first = g_build_filename (root, "first", NULL);
  g_autofree gchar *second = g_build_filename (root, "second", NULL);
  g_autofree gchar *unusable = g_build_filename (root, "file", NULL);
  write_icon (first, "selected.png", 0x0000ccff);
  g_assert_true (g_file_set_contents (unusable, "file", -1, &error));
  g_autoptr (MeshIconList) list = mesh_icon_list_new (NULL, first, NULL, NULL, NULL, &error);
  g_assert_no_error (error);
  mesh_icon_list_set_default (list, "selected");
  g_assert_false (mesh_icon_list_set_directory (list, unusable, &error));
  g_assert_nonnull (error);
  g_clear_error (&error);
  g_assert_cmpstr (mesh_icon_list_directory (list), ==, first);
  g_autoptr (GdkPaintable) unchanged = mesh_icon_list_lookup (list, "default", 16, 1);
  assert_icon_color (unchanged, 0x0000ccff);
  g_assert_true (mesh_icon_list_set_directory (list, second, &error));
  g_assert_cmpstr (mesh_icon_list_default_key (list), ==, "logo");
  g_assert_false (mesh_icon_list_has_file (list, "selected"));
  g_assert_true (mesh_icon_list_set_directory (list, first, &error));
  g_assert_no_error (error);
  g_assert_cmpstr (mesh_icon_list_default_key (list), ==, "selected");
  mesh_icon_list_stop_watching (list);
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

gint
main (gint argc, gchar **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add_func ("/icons/catalog", catalog);
  g_test_add_func ("/icons/embedded-precedence", embedded_icon_precedence);
  g_test_add_func ("/icons/directory-switch", icons_directory_switch);
  return g_test_run ();
}
