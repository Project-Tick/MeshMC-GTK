#include <string.h>

#include <gio/gio.h>
#include <glib.h>

/* Drives the launcher part JAR end to end: the launch script feeds JavaCheck
 * through the wrapper as if it were the game, using the same JVM and class
 * resolution the game launch uses. */

static gchar *java;
static gchar *launcher_jar;
static gchar *game_jar;

typedef struct
{
  const gchar *name;
  gchar *script;
  gboolean success;
  const gchar *expect;
  const gchar *also;
} Case;

static void
run_case (gconstpointer data)
{
  const Case *test = data;
  g_autoptr (GError) error = NULL;
  g_autofree gchar *classpath = g_strdup_printf ("%s%s%s", launcher_jar, G_SEARCHPATH_SEPARATOR_S, game_jar);
  const gchar *argv[] = { java, "-cp", classpath, "org.gnome.gitlab.msduman.meshmc.EntryPoint", NULL };
  g_autoptr (GSubprocess) process = g_subprocess_newv (argv,
                                                       G_SUBPROCESS_FLAGS_STDIN_PIPE | G_SUBPROCESS_FLAGS_STDOUT_PIPE |
                                                           G_SUBPROCESS_FLAGS_STDERR_MERGE,
                                                       &error);
  g_assert_no_error (error);
  g_autofree gchar *output = NULL;
  g_assert_true (g_subprocess_communicate_utf8 (process, test->script, NULL, &output, NULL, &error));
  g_assert_no_error (error);
  g_assert_true (g_subprocess_get_if_exited (process));
  g_assert_cmpint (g_subprocess_get_successful (process), ==, test->success);
  g_assert_nonnull (strstr (output, test->expect));
  if (test->also)
    g_assert_nonnull (strstr (output, test->also));
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  java = g_find_program_in_path ("java");
  launcher_jar = g_strdup (g_getenv ("MESH_JAVA_LAUNCH_JAR"));
  game_jar = g_strdup (g_getenv ("MESH_TEST_JAVA_JAR"));
  if (!java || !launcher_jar || !g_file_test (launcher_jar, G_FILE_TEST_IS_REGULAR) ||
      !game_jar || !g_file_test (game_jar, G_FILE_TEST_IS_REGULAR))
    {
      g_test_message ("Java or the launcher part JAR is unavailable; skipping.");
      return g_test_run ();
    }
  Case cases[] = {
    { "launch",
      g_strdup_printf ("mainClass JavaCheck\ncp %s\nnatives .\nuserName Tester\nsessionId 0:0:0\n"
                       "windowParams 854x480\nlauncher onesix\nlaunch\n",
                       game_jar),
      TRUE, "java.version=", "Using onesix launcher." },
    { "abort", g_strdup ("launcher onesix\nabort\n"), FALSE, "Launch aborted by the launcher.", NULL },
    { "invalid-type", g_strdup ("launcher bogus\nlaunch\n"), FALSE, "Invalid launcher type: bogus", NULL },
    { "missing-arguments", g_strdup ("launcher onesix\nlaunch\n"), FALSE, "Not enough arguments.", NULL },
    { "no-launcher", g_strdup ("cp x\nnatives .\nuserName a\nsessionId b\nlaunch\n"), FALSE,
      "No valid launcher implementation specified.", NULL },
  };
  for (guint i = 0; i < G_N_ELEMENTS (cases); ++i)
    {
      g_autofree gchar *path = g_strconcat ("/launcher-part/", cases[i].name, NULL);
      g_test_add_data_func_full (path, &cases[i], run_case, NULL);
    }
  return g_test_run ();
}
