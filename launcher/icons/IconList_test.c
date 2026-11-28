#include "FileSystem.h"
#include "icons/CappedIconEngine.h"
#include "icons/IconList.h"

static void catalog(void)
{
    g_autoptr(GError) error = NULL;
    g_autofree gchar *root = g_dir_make_tmp("meshmc-icons-XXXXXX", &error);
    g_assert_no_error(error);
    g_autofree gchar *directory = g_build_filename(root, "icons", NULL);
    g_autofree gchar *image = g_build_filename(root, "downloaded", NULL);
    g_autoptr(GdkPixbuf) original = gdk_pixbuf_new(GDK_COLORSPACE_RGB, TRUE, 8, 640, 320);
    gdk_pixbuf_fill(original, 0xcc0044ff);
    g_assert_true(gdk_pixbuf_save(original, image, "png", &error, NULL));
    g_assert_no_error(error);

    g_autoptr(MeshIconList) list = mesh_icon_list_new(NULL, directory, NULL, NULL, NULL, &error);
    g_assert_no_error(error);
    g_autoptr(MeshIcon) builtin = mesh_icon_list_find(list, "chicken_legacy");
    g_assert_nonnull(builtin);
    g_assert_true(mesh_icon_is_builtin(builtin));
    g_autoptr(GdkPaintable) builtin_pixels = mesh_icon_list_lookup(list, "chicken_legacy", 64, 1);
    g_assert_nonnull(builtin_pixels);

    g_assert_true(mesh_icon_list_install(list, image, "chicken_legacy", &error));
    g_assert_no_error(error);
    g_assert_true(mesh_icon_list_has_file(list, "chicken_legacy"));
    mesh_icon_list_set_default(list, "chicken_legacy");
    g_autoptr(GdkPaintable) custom = mesh_icon_list_lookup(list, "default", 128, 2);
    g_assert_true(MESH_IS_FILE_ICON(custom));
    g_autoptr(GdkPixbuf) capped = mesh_file_icon_pixels(MESH_FILE_ICON(custom), 128, 128);
    g_assert_nonnull(capped);
    g_assert_cmpint(gdk_pixbuf_get_width(capped), ==, 512);
    g_assert_cmpint(gdk_pixbuf_get_height(capped), ==, 256);

    g_assert_true(mesh_icon_list_rename(list, "chicken_legacy", "renamed", &error));
    g_assert_no_error(error);
    g_assert_cmpstr(mesh_icon_list_default_key(list), ==, "renamed");
    g_assert_false(mesh_icon_list_has_file(list, "chicken_legacy"));
    g_assert_true(mesh_icon_list_delete(list, "renamed", &error));
    g_assert_no_error(error);
    g_assert_cmpstr(mesh_icon_list_default_key(list), ==, "logo");
    mesh_icon_list_stop_watching(list);
    g_assert_true(mesh_fs_remove(root, &error));
    g_assert_no_error(error);
}

int main(int argc, char **argv)
{
    g_test_init(&argc, &argv, NULL);
    g_test_add_func("/icons/catalog", catalog);
    return g_test_run();
}
