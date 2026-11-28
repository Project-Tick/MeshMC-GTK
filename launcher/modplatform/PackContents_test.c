#include "FileSystem.h"
#include "modplatform/PackContents.h"

static GPtrArray *paths_from(const gchar *const *paths)
{
    GPtrArray *result = g_ptr_array_new();
    for (; *paths; ++paths)
        g_ptr_array_add(result, (gpointer)*paths);
    return result;
}

static void assert_paths(GPtrArray *actual, const gchar *const *expected)
{
    g_assert_nonnull(actual);
    guint count = 0;
    for (; expected[count]; ++count)
    {
        g_assert_cmpuint(count, <, actual->len);
        g_assert_cmpstr(actual->pdata[count], ==, expected[count]);
    }
    g_assert_cmpuint(actual->len, ==, count);
}

static void round_trip(void)
{
    const struct
    {
        const gchar *input[4];
        const gchar *expected[3];
    } cases[] = {
        {{"mods/sodium.jar", "config/sodium.txt"}, {"config/sodium.txt", "mods/sodium.jar"}},
        {{"mods/b.jar", "mods/a.jar", "mods/b.jar"}, {"mods/a.jar", "mods/b.jar"}},
        {{"mods/ok.jar", "../escape.jar", "/etc/passwd"}, {"mods/ok.jar"}},
        {{NULL}, {NULL}},
    };
    g_autoptr(GError) error = NULL;
    g_autofree gchar *root = g_dir_make_tmp("meshmc-pack-XXXXXX", &error);
    g_assert_no_error(error);
    for (guint i = 0; i < G_N_ELEMENTS(cases); ++i)
    {
        g_autoptr(GPtrArray) input = paths_from(cases[i].input);
        g_assert_true(mesh_pack_contents_write(root, input, &error));
        g_assert_no_error(error);
        g_autoptr(GPtrArray) actual = mesh_pack_contents_read(root, &error);
        g_assert_no_error(error);
        assert_paths(actual, cases[i].expected);
    }
    g_assert_true(mesh_fs_remove(root, NULL));
}

static void invalid_manifest(void)
{
    const gchar *invalid[] = {
        "{\"formatVersion\":2,\"paths\":[\"mods/sodium.jar\"]}",
        "{\"formatVersion\":1,\"paths\":",
        "{\"formatVersion\":1}",
    };
    g_autoptr(GError) error = NULL;
    g_autofree gchar *root = g_dir_make_tmp("meshmc-pack-XXXXXX", &error);
    g_assert_no_error(error);
    g_assert_null(mesh_pack_contents_read(root, &error));
    g_assert_nonnull(error);
    g_clear_error(&error);
    g_autofree gchar *path = mesh_pack_contents_path(root);
    for (guint i = 0; i < G_N_ELEMENTS(invalid); ++i)
    {
        g_assert_true(g_file_set_contents(path, invalid[i], -1, &error));
        g_assert_no_error(error);
        g_assert_null(mesh_pack_contents_read(root, &error));
        g_assert_nonnull(error);
        g_clear_error(&error);
    }
    g_assert_true(mesh_fs_remove(root, NULL));
}

static void normalize(void)
{
    const gchar *valid[] = {"mods/sodium.jar", "mods\\sodium.jar", "./mods//sodium.jar", "config/../mods/sodium.jar"};
    const gchar *invalid[] = {"", ".", "../outside.jar", "mods/../../outside.jar", "/etc/passwd", "C:\\outside.jar"};
    for (guint i = 0; i < G_N_ELEMENTS(valid); ++i)
    {
        g_autofree gchar *normalized = mesh_pack_contents_normalize(valid[i]);
        g_assert_cmpstr(normalized, ==, "mods/sodium.jar");
    }
    for (guint i = 0; i < G_N_ELEMENTS(invalid); ++i)
    {
        g_autofree gchar *normalized = mesh_pack_contents_normalize(invalid[i]);
        g_assert_null(normalized);
    }
}

static void stale(void)
{
    const struct
    {
        const gchar *previous[3];
        const gchar *incoming[3];
        const gchar *expected[3];
    } cases[] = {
        {{"mods/kept.jar", "mods/dropped.jar"}, {"mods/kept.jar"}, {"mods/dropped.jar", "mods/dropped.jar.disabled"}},
        {{"mods/pack.jar"}, {NULL}, {"mods/pack.jar", "mods/pack.jar.disabled"}},
        {{"mods/dropped.jar.disabled"}, {NULL}, {"mods/dropped.jar", "mods/dropped.jar.disabled"}},
        {{"mods/flipped.jar"}, {"mods/flipped.jar.disabled"}, {"mods/flipped.jar"}},
        {{"mods/flipped.jar.disabled"}, {"mods/flipped.jar"}, {"mods/flipped.jar.disabled"}},
        {{"mods/.disabled"}, {NULL}, {"mods/.disabled"}},
        {{"mods/a.jar", "config/a.txt"}, {"mods/a.jar", "config/a.txt"}, {NULL}},
        {{"mods\\a.jar"}, {"mods/a.jar"}, {NULL}},
    };
    for (guint i = 0; i < G_N_ELEMENTS(cases); ++i)
    {
        g_autoptr(GPtrArray) previous = paths_from(cases[i].previous);
        g_autoptr(GPtrArray) incoming = paths_from(cases[i].incoming);
        g_autoptr(GPtrArray) actual = mesh_pack_contents_stale(previous, incoming);
        assert_paths(actual, cases[i].expected);
    }
}

int main(int argc, char **argv)
{
    g_test_init(&argc, &argv, NULL);
    g_test_add_func("/pack-contents/round-trip", round_trip);
    g_test_add_func("/pack-contents/invalid-manifest", invalid_manifest);
    g_test_add_func("/pack-contents/normalize", normalize);
    g_test_add_func("/pack-contents/stale", stale);
    return g_test_run();
}
