#include "Version.h"

static void compare_versions(void)
{
    const struct { const gchar *left; const gchar *right; gint sign; } cases[] = {
        {"1.2.0", "1.2.0", 0},
        {"1.2", "1.2.0", 0},
        {"1.2.0", "1.2", 0},
        {"1.42", "1.42", 0},
        {"1.2.0", "1.2.1", -1},
        {"1.2.0", "1.3.0", -1},
        {"1.2.0", "2.2.0", -1},
        {"1.2", "1.2.1", -1},
        {"1.2", "1.3.0", -1},
        {"1.2", "2.2.0", -1},
        {"1.41", "1.42", -1},
        {"1.2.1", "1.2.0", 1},
        {"1.3.0", "1.2.0", 1},
        {"2.2.0", "1.2.0", 1},
        {"1.2.1", "1.2", 1},
        {"1.3.0", "1.2", 1},
        {"2.2.0", "1.2", 1},
        {"1.42", "1.41", 1},
        {"001.2", "1.2", 0},
        {"1.2-alpha", "1.2-beta", -1},
        {NULL, "0.0", 0},
        {"", "0.0", -1},
    };
    for (guint i = 0; i < G_N_ELEMENTS(cases); ++i)
    {
        const gint comparison = mesh_version_compare(cases[i].left, cases[i].right);
        g_assert_cmpint((comparison > 0) - (comparison < 0), ==, cases[i].sign);
    }
}

int main(int argc, char **argv)
{
    g_test_init(&argc, &argv, NULL);
    g_test_add_func("/version/compare", compare_versions);
    return g_test_run();
}
