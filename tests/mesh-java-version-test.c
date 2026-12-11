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

static JsonObject *
runtime_object (const gchar *text)
{
  g_autoptr (GError) error = NULL;
  g_autoptr (JsonParser) parser = json_parser_new ();
  g_assert_true (json_parser_load_from_data (parser, text, -1, &error));
  g_assert_no_error (error);
  return json_object_ref (json_node_get_object (json_parser_get_root (parser)));
}

static void
runtime_manifest (void)
{
  g_autoptr (GError) error = NULL;
  g_autoptr (JsonObject) manifest = runtime_object (
      "{\"runtimes\":[{\"name\":\"Test JDK\",\"url\":\"https://example.test/runtime.zip\",\"downloadType\":\"archive\","
      "\"packageType\":\"jdk\",\"runtimeOS\":\"linux-arm64\",\"vendor\":\"Test Vendor\",\"releaseTime\":\"2026-11-01\","
      "\"version\":{\"major\":21,\"minor\":0,\"security\":5,\"build\":11},\"checksum\":{\"hash\":\"sample\",\"type\":\"sha256\"}},"
      "{\"version\":{\"major\":17,\"security\":-1}}]}");
  g_autoptr (GPtrArray) runtimes = mesh_java_runtime_parse (manifest, &error);
  g_assert_no_error (error);
  g_assert_cmpuint (runtimes->len, ==, 2);
  g_autoptr (MeshJavaRuntime) runtime = mesh_java_runtime_copy (runtimes->pdata[0]);
  const MeshJavaRuntime *minimal = runtimes->pdata[1];
  g_autofree gchar *plain_version = mesh_java_runtime_format_version (&minimal->version);
  g_assert_cmpstr (plain_version, ==, "17.0.0");
  g_assert_cmpstr (minimal->checksum_type, ==, "");
  g_clear_pointer (&runtimes, g_ptr_array_unref);
  g_assert_cmpstr (runtime->name, ==, "Test JDK");
  g_assert_cmpstr (runtime->url, ==, "https://example.test/runtime.zip");
  g_assert_cmpstr (runtime->vendor, ==, "Test Vendor");
  g_assert_cmpstr (runtime->download_type, ==, "archive");
  g_assert_cmpstr (runtime->package_type, ==, "jdk");
  g_assert_cmpstr (runtime->runtime_os, ==, "linux-arm64");
  g_assert_cmpstr (runtime->release_time, ==, "2026-11-01");
  g_assert_cmpstr (runtime->checksum_type, ==, "sha256");
  g_assert_cmpstr (runtime->checksum_hash, ==, "sample");
  g_autofree gchar *version = mesh_java_runtime_format_version (&runtime->version);
  g_assert_cmpstr (version, ==, "21.0.5+11");
}

static void
runtime_index (void)
{
  g_autoptr (GError) error = NULL;
  g_autoptr (JsonObject) index = runtime_object (
      "{\"name\":\"Mojang\",\"versions\":[{\"version\":\"21.0.5\",\"sha256\":\"hash\","
      "\"releaseTime\":\"2026-11-01\",\"recommended\":true},{\"version\":\"17.0.3\"}]}");
  g_autoptr (GPtrArray) entries = mesh_java_runtime_parse_index (index, "net.minecraft.java", &error);
  g_assert_no_error (error);
  g_assert_cmpuint (entries->len, ==, 2);
  const MeshJavaRuntimeIndexEntry *current = entries->pdata[0];
  const MeshJavaRuntimeIndexEntry *older = entries->pdata[1];
  g_assert_cmpstr (current->uid, ==, "net.minecraft.java");
  g_assert_cmpstr (current->name, ==, "Mojang");
  g_assert_cmpstr (current->version_id, ==, "21.0.5");
  g_assert_cmpstr (current->sha256, ==, "hash");
  g_assert_cmpstr (current->release_time, ==, "2026-11-01");
  g_assert_true (current->recommended);
  g_assert_false (older->recommended);
  g_assert_cmpstr (older->sha256, ==, "");
}

static void
invalid_runtime_lists (void)
{
  g_autoptr (GError) error = NULL;
  g_autoptr (JsonObject) missing = runtime_object ("{}");
  g_autoptr (JsonObject) wrong_shape = runtime_object ("{\"runtimes\":[{},null],\"versions\":[{},42]}");
  JsonObject *inputs[] = { missing, wrong_shape };
  for (guint i = 0; i < G_N_ELEMENTS (inputs); ++i)
    {
      g_autoptr (GPtrArray) manifest = mesh_java_runtime_parse (inputs[i], &error);
      g_assert_null (manifest);
      g_assert_nonnull (error);
      g_clear_error (&error);
      g_autoptr (GPtrArray) index = mesh_java_runtime_parse_index (inputs[i], "net.minecraft.java", &error);
      g_assert_null (index);
      g_assert_nonnull (error);
      g_clear_error (&error);
    }
}

gint
main (gint argc, gchar **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add_func ("/java-version/parse", parse);
  g_test_add_func ("/java-version/compare", compare);
  g_test_add_func ("/java-version/permgen", permgen);
  g_test_add_func ("/java-version/runtime-manifest", runtime_manifest);
  g_test_add_func ("/java-version/runtime-index", runtime_index);
  g_test_add_func ("/java-version/invalid-runtime-lists", invalid_runtime_lists);
  return g_test_run ();
}
