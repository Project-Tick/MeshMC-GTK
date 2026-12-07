#include "mesh-direct-java-launch.h"

static void
policy_values (void)
{
  g_assert_cmpstr (mesh_minecraft_launch_policy_value (MESH_MINECRAFT_LAUNCH_AUTO), ==, "Auto");
  g_assert_cmpstr (mesh_minecraft_launch_policy_value (MESH_MINECRAFT_LAUNCH_LAUNCHER_PART), ==, "LauncherPart");
  g_assert_cmpstr (mesh_minecraft_launch_policy_value (MESH_MINECRAFT_LAUNCH_DIRECT), ==, "DirectJava");
}

static void
policy_parse_valid (void)
{
  g_assert_cmpint (mesh_minecraft_launch_policy_parse ("Auto", MESH_MINECRAFT_LAUNCH_DIRECT), ==, MESH_MINECRAFT_LAUNCH_AUTO);
  g_assert_cmpint (mesh_minecraft_launch_policy_parse ("LauncherPart", MESH_MINECRAFT_LAUNCH_AUTO), ==, MESH_MINECRAFT_LAUNCH_LAUNCHER_PART);
  g_assert_cmpint (mesh_minecraft_launch_policy_parse ("DirectJava", MESH_MINECRAFT_LAUNCH_AUTO), ==, MESH_MINECRAFT_LAUNCH_DIRECT);
  for (guint policy = 0; policy < MESH_MINECRAFT_LAUNCH_POLICY_COUNT; ++policy)
    {
      g_assert_true (mesh_minecraft_launch_policy_valid (mesh_minecraft_launch_policy_value ((MeshMinecraftLaunchPolicy) policy)));
      g_assert_cmpint (mesh_minecraft_launch_policy_parse (mesh_minecraft_launch_policy_value ((MeshMinecraftLaunchPolicy) policy),
                                                           MESH_MINECRAFT_LAUNCH_AUTO),
                       ==, policy);
    }
}

static void
policy_parse_invalid (void)
{
  const gchar *invalid[] = { NULL, "", "auto", "Directjava", "Launcherpart", "MeshMCPart", "Legacy", "Auto ", "0" };
  for (guint i = 0; i < G_N_ELEMENTS (invalid); ++i)
    {
      g_assert_false (mesh_minecraft_launch_policy_valid (invalid[i]));
      g_assert_cmpint (mesh_minecraft_launch_policy_parse (invalid[i], MESH_MINECRAFT_LAUNCH_DIRECT), ==, MESH_MINECRAFT_LAUNCH_DIRECT);
    }
}

static void
method_forced (void)
{
  for (gboolean legacy = 0; legacy <= 1; ++legacy)
    for (gboolean main = 0; main <= 1; ++main)
      for (gboolean applet = 0; applet <= 1; ++applet)
        for (gboolean profiler = 0; profiler <= 1; ++profiler)
          {
            g_assert_cmpint (mesh_minecraft_launch_method_resolve (MESH_MINECRAFT_LAUNCH_LAUNCHER_PART, legacy, main, applet, profiler),
                             ==, MESH_MINECRAFT_LAUNCH_METHOD_LAUNCHER_PART);
            g_assert_cmpint (mesh_minecraft_launch_method_resolve (MESH_MINECRAFT_LAUNCH_DIRECT, legacy, main, applet, profiler),
                             ==, MESH_MINECRAFT_LAUNCH_METHOD_DIRECT);
          }
}

static void
method_auto (void)
{
  struct
  {
    const gchar *name;
    gboolean legacy, main, applet, profiler;
    MeshMinecraftLaunchMethod method;
  } const cases[] = {
    { "modern", FALSE, TRUE, TRUE, FALSE, MESH_MINECRAFT_LAUNCH_METHOD_DIRECT },
    { "modern-no-applet", FALSE, TRUE, FALSE, FALSE, MESH_MINECRAFT_LAUNCH_METHOD_DIRECT },
    { "applet-era", TRUE, TRUE, TRUE, FALSE, MESH_MINECRAFT_LAUNCH_METHOD_LAUNCHER_PART },
    { "applet-era-no-main", TRUE, FALSE, TRUE, FALSE, MESH_MINECRAFT_LAUNCH_METHOD_LAUNCHER_PART },
    { "applet-only", FALSE, FALSE, TRUE, FALSE, MESH_MINECRAFT_LAUNCH_METHOD_LAUNCHER_PART },
    { "profiled", FALSE, TRUE, TRUE, TRUE, MESH_MINECRAFT_LAUNCH_METHOD_LAUNCHER_PART },
    { "profiled-modern-no-applet", FALSE, TRUE, FALSE, TRUE, MESH_MINECRAFT_LAUNCH_METHOD_LAUNCHER_PART },
    { "broken", FALSE, FALSE, FALSE, FALSE, MESH_MINECRAFT_LAUNCH_METHOD_DIRECT },
  };
  for (guint i = 0; i < G_N_ELEMENTS (cases); ++i)
    g_assert_cmpint (mesh_minecraft_launch_method_resolve (MESH_MINECRAFT_LAUNCH_AUTO, cases[i].legacy, cases[i].main,
                                                           cases[i].applet, cases[i].profiler),
                     ==, cases[i].method);
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add_func ("/launch-method/policy-values", policy_values);
  g_test_add_func ("/launch-method/policy-parse/valid", policy_parse_valid);
  g_test_add_func ("/launch-method/policy-parse/invalid", policy_parse_invalid);
  g_test_add_func ("/launch-method/method/forced", method_forced);
  g_test_add_func ("/launch-method/method/auto", method_auto);
  return g_test_run ();
}
