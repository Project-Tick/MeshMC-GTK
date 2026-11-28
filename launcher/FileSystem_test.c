#include "FileSystem.h"

static void combine_paths(void)
{
    const struct { const gchar *left, *right, *expected; } cases[] = {
        {"/foo/", "/foo/", "/foo/foo"},
        {"foo/", "foo/", "foo/foo"},
        {"/foo", "/foo", "/foo/foo"},
        {"/abc/def", "ghi/jkl", "/abc/def/ghi/jkl"},
        {"/abc/def/", "ghi/jkl", "/abc/def/ghi/jkl"},
        {"alpha/beta", "../gamma", "alpha/gamma"},
        {"alpha", "../../gamma", "../gamma"},
    };
    for (guint i = 0; i < G_N_ELEMENTS(cases); ++i)
    {
        g_autofree gchar *combined = mesh_fs_combine(cases[i].left, cases[i].right);
        g_assert_cmpstr(combined, ==, cases[i].expected);
    }
}

static void bound_paths(void)
{
    const struct { const gchar *relative, *expected; } cases[] = {
        {"a.txt", "a.txt"}, {"a/b/c.txt", "a/b/c.txt"}, {"a/b/", "a/b"},
        {"a/../b.txt", "b.txt"}, {"", ""}, {"./a.txt", "a.txt"},
        {"../a.txt", NULL}, {"a/../../a.txt", NULL}, {"a/b/../../../../../a.txt", NULL},
        {"/etc/passwd", NULL}, {"../target-sibling/a.txt", NULL},
    };
    g_autofree gchar *root = mesh_fs_absolute("target");
    for (guint i = 0; i < G_N_ELEMENTS(cases); ++i)
    {
        g_autofree gchar *clean = mesh_fs_path_inside(root, cases[i].relative);
        g_autofree gchar *expected = cases[i].expected ?
            g_build_filename(root, cases[i].expected, NULL) : NULL;
        g_assert_cmpstr(clean, ==, expected);
    }
}

static void copy_directory(void)
{
    const gchar *source = g_getenv("MESHMC_TEST_DATA");
    g_assert_nonnull(source);
    g_autoptr(GError) error = NULL;
    g_autofree gchar *tmp = g_dir_make_tmp("meshmc-fs-test-XXXXXX", &error);
    g_assert_no_error(error);
    for (guint i = 0; i < 2; ++i)
    {
        g_autofree gchar *input = g_build_filename(source, "test_folder", NULL);
        g_autofree gchar *destination = g_build_filename(tmp, "copy", NULL);
        g_autofree gchar *argument = i == 0 ? g_strdup(input) : g_strconcat(input, G_DIR_SEPARATOR_S, NULL);
        g_assert_true(mesh_fs_copy(argument, destination, TRUE, NULL, NULL, &error));
        g_assert_no_error(error);
        g_autofree gchar *pack = g_build_filename(destination, "pack.mcmeta", NULL);
        g_autofree gchar *assets = g_build_filename(destination, "assets", NULL);
        g_assert_true(g_file_test(pack, G_FILE_TEST_IS_REGULAR));
        g_assert_true(g_file_test(assets, G_FILE_TEST_IS_DIR));
        g_assert_true(mesh_fs_remove(destination, &error));
        g_assert_no_error(error);
    }
    g_assert_true(mesh_fs_remove(tmp, &error));
    g_assert_no_error(error);
}

static void desktop_directory(void)
{
    g_assert_cmpstr(mesh_fs_desktop_directory(), ==, g_get_user_special_dir(G_USER_DIRECTORY_DESKTOP));
}

#ifdef __linux__
static void create_shortcut(void)
{
    const gchar *source = g_getenv("MESHMC_TEST_DATA");
    g_autofree gchar *reference = g_build_filename(source, "FileSystem-test_createShortcut-unix", NULL);
    g_autoptr(GError) error = NULL;
    g_autoptr(GBytes) expected = mesh_fs_read(reference, &error);
    g_assert_no_error(error);
    g_autofree gchar *tmp = g_dir_make_tmp("meshmc-shortcut-test-XXXXXX", &error);
    g_assert_no_error(error);
    const gchar *args[] = {"arg1", "arg2", NULL};
    g_assert_true(mesh_fs_create_shortcut(tmp, "asdfDest", args, "asdf", "", &error));
    g_assert_no_error(error);
    g_autofree gchar *shortcut = g_build_filename(tmp, "asdf.desktop", NULL);
    g_autoptr(GBytes) actual = mesh_fs_read(shortcut, &error);
    g_assert_no_error(error);
    g_assert_true(g_bytes_equal(actual, expected));
    g_assert_true(g_file_test(shortcut, G_FILE_TEST_IS_EXECUTABLE));
    g_assert_true(mesh_fs_remove(tmp, &error));
    g_assert_no_error(error);
}
#endif

int main(int argc, char **argv)
{
    g_test_init(&argc, &argv, NULL);
    g_test_add_func("/fs/combine-paths", combine_paths);
    g_test_add_func("/fs/bound-paths", bound_paths);
    g_test_add_func("/fs/copy-directory", copy_directory);
    g_test_add_func("/fs/desktop-location", desktop_directory);
#ifdef __linux__
    g_test_add_func("/fs/create-shortcut", create_shortcut);
#endif
    return g_test_run();
}
