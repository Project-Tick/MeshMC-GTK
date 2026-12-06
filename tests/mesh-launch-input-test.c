#include "mesh-quick-play-target.h"

typedef struct
{
  const gchar *name;
  const gchar *args[7];
  gboolean success;
  const gchar *message;
} Invocation;

static void
launcher_command (gconstpointer data)
{
  const Invocation *test = data;
  const gchar *args[G_N_ELEMENTS (test->args) + 1] = { g_getenv ("MESH_TEST_LAUNCHER") };
  g_assert_nonnull (args[0]);
  for (guint i = 0; i < G_N_ELEMENTS (test->args); ++i)
    args[i + 1] = test->args[i];
  g_autoptr (GError) error = NULL;
  g_autoptr (GSubprocess) process = g_subprocess_newv (args,
                                                       G_SUBPROCESS_FLAGS_STDOUT_PIPE | G_SUBPROCESS_FLAGS_STDERR_PIPE, &error);
  g_assert_no_error (error);
  g_autofree gchar *out = NULL, *err = NULL;
  g_assert_true (g_subprocess_communicate_utf8 (process, NULL, NULL, &out, &err, &error));
  g_assert_no_error (error);
  g_assert_true (g_subprocess_get_if_exited (process));
  g_assert_cmpint (g_subprocess_get_successful (process), ==, test->success);
  g_assert_nonnull (strstr (test->success ? out : err, test->message));
  if (!test->success)
    g_assert_cmpint (g_subprocess_get_exit_status (process), ==, 1);
}

typedef struct
{
  const gchar *name, *input, *address;
  guint16 port;
} Address;

static void
quick_play_address (gconstpointer data)
{
  const Address *test = data;
  g_autoptr (MeshQuickPlayTarget) target = mesh_quick_play_multiplayer (test->input);
  g_assert_cmpstr (mesh_quick_play_address (target), ==, test->address);
  g_assert_cmpuint (mesh_quick_play_port (target), ==, test->port);
  g_assert_null (mesh_quick_play_world (target));
}

static void
quick_play_world (void)
{
  g_autoptr (MeshQuickPlayTarget) target = mesh_quick_play_singleplayer ("Dünya 01");
  g_assert_cmpstr (mesh_quick_play_world (target), ==, "Dünya 01");
  g_assert_null (mesh_quick_play_address (target));
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  static const Invocation invocations[] = {
    { "help-short", { "-h" }, TRUE, "--launch" },
    { "version", { "--version" }, TRUE, "Version " },
    { "unknown-option", { "--unknown" }, FALSE, "Unknown Option --unknown" },
    { "missing-directory-value", { "--dir" }, FALSE, "Was still expecting arguments for --dir" },
    { "server-and-world", { "--launch=demo", "--server", "example.invalid", "--world", "world" }, FALSE, "--server and --world are mutually exclusive" },
    { "server-without-launch", { "--server=example.invalid" }, FALSE, "require --launch" },
    { "name-without-offline", { "-l", "demo", "-n", "Player" }, FALSE, "--name requires --launch and --offline" },
    { "two-imports", { "--import=first.zip", "second.zip" }, FALSE, "Specify one archive to import" },
  };
  for (guint i = 0; i < G_N_ELEMENTS (invocations); ++i)
    {
      g_autofree gchar *path = g_strconcat ("/launch-input/cli/", invocations[i].name, NULL);
      g_test_add_data_func (path, &invocations[i], launcher_command);
    }
  static const Address addresses[] = {
    { "default-port", "example.invalid", "example.invalid", 25565 },
    { "explicit-port", "example.invalid:25570", "example.invalid", 25570 },
    { "overflow-port", "example.invalid:65536", "example.invalid", 25565 },
    { "unbracketed-ipv6", "2001:db8::25570", "2001:db8::25570", 25565 },
    { "padded-ipv6", "  [2001:db8::1] : 25570  ", "2001:db8::1", 25570 },
  };
  for (guint i = 0; i < G_N_ELEMENTS (addresses); ++i)
    {
      g_autofree gchar *path = g_strconcat ("/launch-input/quick-play/", addresses[i].name, NULL);
      g_test_add_data_func (path, &addresses[i], quick_play_address);
    }
  g_test_add_func ("/launch-input/quick-play/world", quick_play_world);
  return g_test_run ();
}
