#include "mesh-gradle-specifier.h"

static void
coordinates (void)
{
  static const gchar *const entries[][2] = {
    { "org.gradle.test.classifiers:service:1.0", "org/gradle/test/classifiers/service/1.0/service-1.0.jar" },
    { "org.gradle.test.classifiers:service:1.0:jdk15", "org/gradle/test/classifiers/service/1.0/service-1.0-jdk15.jar" },
    { "org.gradle.test.classifiers:service:1.0@jar", "org/gradle/test/classifiers/service/1.0/service-1.0.jar" },
    { "org.gradle.test.classifiers:service:1.0:jdk15@jar", "org/gradle/test/classifiers/service/1.0/service-1.0-jdk15.jar" },
    { "org.gradle.test.classifiers:service:1.0:jdk15@jar.pack.xz", "org/gradle/test/classifiers/service/1.0/service-1.0-jdk15.jar.pack.xz" },
    { "id.software:doom:1.666:demons@wad", "id/software/doom/1.666/doom-1.666-demons.wad" },
    { "org:gradle.test:class:::ifiers:service:1.0::", NULL },
    { "group:artifact:1.0@", NULL },
    { "I like turtles", NULL },
    { "", NULL },
    { "herp.derp:artifact", NULL },
    { "group:artifact:../elsewhere", NULL },
    { "group:artifact:1@jar@zip", NULL },
  };
  for (guint i = 0; i < G_N_ELEMENTS (entries); ++i)
    {
      g_autoptr (MeshGradleSpecifier) spec = mesh_gradle_specifier_new (entries[i][0]);
      g_autofree gchar *serialized = mesh_gradle_specifier_serialize (spec);
      g_autofree gchar *path = mesh_gradle_specifier_path (spec, NULL, NULL);
      g_assert_cmpstr (serialized, ==, entries[i][0]);
      g_assert_cmpint (mesh_gradle_specifier_valid (spec), ==, entries[i][1] != NULL);
      g_assert_cmpstr (path, ==, entries[i][1]);
    }
}

static void
overrides (void)
{
  g_autoptr (MeshGradleSpecifier) spec = mesh_gradle_specifier_new ("group:artifact:1.0:client@zip");
  g_autoptr (MeshGradleSpecifier) newer = mesh_gradle_specifier_new ("group:artifact:2.0:client");
  g_autoptr (MeshGradleSpecifier) other = mesh_gradle_specifier_new ("group:artifact:2.0");
  g_assert_true (mesh_gradle_specifier_match_name (spec, newer));
  g_assert_false (mesh_gradle_specifier_match_name (spec, other));
  g_autofree gchar *path = mesh_gradle_specifier_path (spec, "native", NULL);
  g_assert_cmpstr (path, ==, "group/artifact/1.0/artifact-1.0-native.zip");
  g_assert_null (mesh_gradle_specifier_path (spec, NULL, "../other.jar"));
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add_func ("/gradle/coordinates", coordinates);
  g_test_add_func ("/gradle/overrides", overrides);
  return g_test_run ();
}
