#include "mesh-java-runtime.h"
#include "mesh-java-version.h"

static void
parse (void)
{
  const struct
  {
    const gchar *text;
    gint major;
    gint minor;
    gint security;
    const gchar *prerelease;
  } cases[] = {
    { "1.6.0_33", 6, 0, 33, "" },
    { "1.9.0_1-ea", 9, 0, 1, "ea" },
    { "9", 9, 0, 0, "" },
    { "9.1", 9, 1, 0, "" },
    { "9.0.1", 9, 0, 1, "" },
    { "9-ea", 9, 0, 0, "ea" },
    { "9.0.1-ea", 9, 0, 1, "ea" },
  };
  for (guint i = 0; i < G_N_ELEMENTS (cases); ++i)
    {
      g_auto (MeshJavaVersion) version = mesh_java_version_parse (cases[i].text);
      g_assert_true (version.parseable);
      g_assert_cmpstr (version.text, ==, cases[i].text);
      g_assert_cmpint (version.major, ==, cases[i].major);
      g_assert_cmpint (version.minor, ==, cases[i].minor);
      g_assert_cmpint (version.security, ==, cases[i].security);
      g_assert_cmpstr (version.prerelease, ==, cases[i].prerelease);
    }
}

static void
compare (void)
{
  const struct
  {
    const gchar *left;
    const gchar *right;
    gint order;
  } cases[] = {
    { "1.6.0_33", "6.0.33", 0 },
    { "1.5.0_33", "1.6.0_33", -1 },
    { "9", "9.0.1", -1 },
    { "9.0.1", "9", 1 },
    { "9.1", "9.0.1", 1 },
    { "9.0.1", "9.1", -1 },
    { "9.1", "9", 1 },
    { "9", "9.1", -1 },
    { "9", "9.0", 0 },
    { "9", "9.0.0", 0 },
    { "9.0", "9.0.0", 0 },
    { "9-ea", "9", -1 },
    { "9", "9.0.1-ea", -1 },
    { "9.0.1-ea", "9", 1 },
    { "9-1", "9-1", 0 },
    { "9-1", "9-2", -1 },
    { "9-5", "9-20", -1 },
    { "9-rc1", "9-rc2", -1 },
    { "9-rc5", "9-rc20", -1 },
    { "9-rc", "9-rc2", -1 },
    { "9-ea", "9-rc", -1 },
    { "1.8.0_22", "9", 1 },
  };
  for (guint i = 0; i < G_N_ELEMENTS (cases); ++i)
    {
      g_auto (MeshJavaVersion) left = mesh_java_version_parse (cases[i].left);
      g_auto (MeshJavaVersion) right = mesh_java_version_parse (cases[i].right);
      const gint result = mesh_java_version_compare (&left, &right);
      g_assert_cmpint ((result > 0) - (result < 0), ==, cases[i].order);
    }
}

static void
permgen (void)
{
  const struct
  {
    const gchar *text;
    gboolean needed;
  } cases[] = {
    { "1.6.0_33", TRUE },
    { "1.7.0_60", TRUE },
    { "1.8.0_22", FALSE },
    { "9-ea", FALSE },
    { "9.2.4", FALSE },
  };
  for (guint i = 0; i < G_N_ELEMENTS (cases); ++i)
    {
      g_auto (MeshJavaVersion) version = mesh_java_version_parse (cases[i].text);
      g_assert_cmpint (mesh_java_version_requires_permgen (&version), ==, cases[i].needed);
    }
}

static void
runtime_index (void)
{
  g_autoptr (GError) error = NULL;
  g_autoptr (JsonParser) parser = json_parser_new ();
  g_assert_true (json_parser_load_from_data (parser, "{\"available_releases\":[8,17,21]}", -1, &error));
  g_assert_no_error (error);
  g_autoptr (GArray) releases = mesh_java_runtime_parse_release_index (json_parser_get_root (parser), &error);
  g_assert_no_error (error);
  g_assert_cmpuint (releases->len, ==, 3);
  g_assert_cmpint (g_array_index (releases, gint, 0), ==, 21);
  g_assert_cmpint (g_array_index (releases, gint, 2), ==, 8);
}

static void
invalid_runtime_index (void)
{
  g_autoptr (GError) error = NULL;
  g_autoptr (JsonParser) parser = json_parser_new ();
  g_assert_true (json_parser_load_from_data (parser, "{\"available_releases\":[0]}", -1, &error));
  g_assert_no_error (error);
  g_autoptr (GArray) releases = mesh_java_runtime_parse_release_index (json_parser_get_root (parser), &error);
  g_assert_null (releases);
  g_assert_nonnull (error);
}

gint
main (gint argc, gchar **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add_func ("/java-version/parse", parse);
  g_test_add_func ("/java-version/compare", compare);
  g_test_add_func ("/java-version/permgen", permgen);
  g_test_add_func ("/java-version/runtime-index", runtime_index);
  g_test_add_func ("/java-version/invalid-runtime-index", invalid_runtime_index);
  return g_test_run ();
}
