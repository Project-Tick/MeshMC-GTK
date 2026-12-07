#include <stdio.h>
#include <string.h>

#include <glib/gstdio.h>

#include "mesh-base-external-tool.h"
#include "mesh-check-java.h"
#include "mesh-file-system.h"
#include "mesh-ini-settings-object.h"
#include "mesh-jprofiler.h"
#include "mesh-jvisualvm.h"
#include "mesh-launch-task.h"
#include "mesh-lookup-server-address.h"
#include "mesh-mcedit-tool.h"
#include "mesh-post-launch-command.h"
#include "mesh-pre-launch-command.h"
#include "mesh-sequential-task.h"
#include "mesh-text-print.h"
#include "mesh-update.h"

typedef struct
{
  MeshInstance parent;
  gboolean online;
} TestInstance;
typedef struct
{
  MeshInstanceClass parent;
} TestInstanceClass;

G_DEFINE_TYPE (TestInstance, test_instance, MESH_TYPE_INSTANCE)
static MeshTask *
create_update (MeshInstance *instance, gboolean online)
{
  ((TestInstance *) instance)->online = online;
  return MESH_TASK (mesh_sequential_task_new ());
}
static void
test_instance_class_init (TestInstanceClass *klass)
{
  MESH_INSTANCE_CLASS (klass)->create_update_task = create_update;
}
static void
test_instance_init (TestInstance *instance)
{
  (void) instance;
}

typedef struct
{
  gboolean ready;
  gboolean requested;
  gboolean abort;
  GMainLoop *loop;
} Run;
static gchar *test_executable;

typedef struct
{
  MeshLaunchTask *launch;
  const gchar *message;
  gboolean ready;
  gboolean aborted;
} ProfileRun;

static void
profiler_ready (MeshProfiler *profiler, const gchar *message, ProfileRun *run)
{
  (void) profiler;
  g_assert_true (mesh_launch_task_waiting (run->launch));
  g_assert_cmpstr (message, ==, run->message);
  run->ready = TRUE;
  mesh_launch_task_proceed (run->launch);
}

static void
profiler_aborted (MeshProfiler *profiler, const gchar *message, ProfileRun *run)
{
  (void) profiler;
  g_assert_cmpstr (message, ==, run->message);
  run->aborted = TRUE;
}

static void
copy_profiler_fixture (const gchar *path)
{
  g_autoptr (GFile) source = g_file_new_for_path (test_executable);
  g_autoptr (GFile) target = g_file_new_for_path (path);
  g_autoptr (GError) error = NULL;
  g_assert_true (g_file_copy (source, target, G_FILE_COPY_NONE, NULL, NULL, NULL, &error));
  g_assert_no_error (error);
#ifndef G_OS_WIN32
  g_assert_cmpint (g_chmod (path, 0700), ==, 0);
#endif
}

static void
ready (MeshLaunchTask *task, Run *run)
{
  g_assert_true (mesh_launch_task_waiting (task));
  g_assert_cmpint (mesh_launch_task_pid (task), >, 0);
  run->ready = TRUE;
  if (run->abort)
    g_assert_true (mesh_task_abort (MESH_TASK (task)));
  else
    mesh_launch_task_proceed (task);
}
static void
requested (MeshLaunchTask *task, MeshTask *child, Run *run)
{
  g_assert_true (mesh_launch_task_waiting (task));
  g_assert_cmpint (mesh_task_state (child), ==, MESH_TASK_IDLE);
  run->requested = TRUE;
  mesh_launch_task_proceed (task);
}
static void
finished (MeshTask *task, Run *run)
{
  g_assert_false (mesh_instance_is_running (mesh_launch_task_instance (MESH_LAUNCH_TASK (task))));
  g_main_loop_quit (run->loop);
}

typedef enum
{
  NORMAL,
  ABORT,
  JVISUALVM,
  JPROFILER,
  PROFILER_FAILURE
} LaunchMode;

static void
pipeline (LaunchMode mode)
{
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-launch-XXXXXX", &error);
  g_assert_no_error (error);
  g_autofree gchar *config = g_build_filename (root, "instance.cfg", NULL);
  g_autoptr (MeshSettings) settings = mesh_ini_settings_new (config, &error);
  g_assert_no_error (error);
  g_autofree gchar *pre = g_strdup_printf ("\"%s\" --command-hook pre", test_executable);
  g_autofree gchar *post = g_strdup_printf ("\"%s\" --command-hook post", test_executable);
  mesh_settings_register_key (settings, "PreLaunchCommand", g_variant_new_string (pre));
  mesh_settings_register_key (settings, "PostExitCommand", g_variant_new_string (post));
  mesh_settings_register_key (settings, "lastLaunchTime", g_variant_new_int64 (0));
  const gchar *checker = g_getenv ("MESH_TEST_JAVA_JAR");
  g_autofree gchar *java = checker ? g_find_program_in_path ("java") : NULL;
  if (java)
    {
      mesh_settings_register_key (settings, "JavaPath", g_variant_new_string (java));
      mesh_settings_register_key (settings, "JavaVersion", g_variant_new_string (""));
      mesh_settings_register_key (settings, "JavaArchitecture", g_variant_new_string (""));
      mesh_settings_register_key (settings, "JavaVendor", g_variant_new_string (""));
      mesh_settings_register_key (settings, "JavaTimestamp", g_variant_new_int64 (0));
    }
  g_autoptr (MeshInstance) instance = g_object_new (test_instance_get_type (), NULL);
  const MeshInstanceSettings backend = mesh_settings_instance_backend (settings);
  mesh_instance_initialize (instance, root, &backend);

  g_autoptr (MeshLaunchTask) launch = mesh_launch_task_new (instance);
  g_autoptr (GHashTable) censor = g_hash_table_new (g_str_hash, g_str_equal);
  g_hash_table_insert (censor, "SECRET", "[redacted]");
  mesh_launch_task_set_censor (launch, censor);
  g_autoptr (MeshQuickPlayTarget) address = mesh_quick_play_multiplayer ("[2001:db8::1]:25566");
  g_assert_cmpstr (mesh_quick_play_address (address), ==, "2001:db8::1");
  g_assert_cmpuint (mesh_quick_play_port (address), ==, 25566);
  g_autoptr (MeshLaunchStep) lookup = mesh_launch_server_lookup_new (address);
  g_autoptr (MeshLaunchStep) update = mesh_launch_update_step_new (MESH_NET_ONLINE);
  g_autoptr (MeshLaunchStep) before = mesh_launch_pre_command_new (root);
  g_autoptr (MeshLaunchStep) after = mesh_launch_post_command_new (root);
  g_autoptr (MeshLaunchStep) text = mesh_launch_text_line_step_new ("Preparation", MESH_LOG_LAUNCHER);
  const gchar *argv[] = { test_executable, "--game-fixture", NULL };
  g_autoptr (GBytes) script = g_bytes_new_static ("setup\n", 6);
  g_autoptr (GBytes) activate = g_bytes_new_static ("launch\n", 7);
  const MeshLaunchProcessOptions process = { .argv = argv, .working_directory = root, .initial_input = script, .activation_input = activate };
  g_autoptr (MeshLaunchStep) game = mesh_launch_game_process_new (&process);
  g_autoptr (MeshLaunchStep) check_java = java ? mesh_launch_check_java_new (checker, NULL) : NULL;
  if (check_java)
    g_assert_true (mesh_launch_task_append (launch, check_java));
  g_assert_true (mesh_launch_task_append (launch, lookup));
  g_assert_true (mesh_launch_task_append (launch, update));
  g_assert_true (mesh_launch_task_append (launch, before));
  g_assert_true (mesh_launch_task_append (launch, game));
  g_assert_true (mesh_launch_task_append (launch, after));
  g_assert_true (mesh_launch_task_prepend (launch, text));

  g_autoptr (GMainLoop) loop = g_main_loop_new (NULL, FALSE);
  Run run = { .abort = mode == ABORT, .loop = loop };
  ProfileRun profile = { .launch = launch };
  if (mode == NORMAL || mode == ABORT)
    g_signal_connect (launch, "ready-for-launch", G_CALLBACK (ready), &run);
  else
    {
      mesh_external_tools_register_settings (settings);
      g_autoptr (MeshProfiler) profiler = NULL;
      if (mode == JPROFILER)
        {
          g_autofree gchar *bin = g_build_filename (root, "bin", NULL);
          g_assert_true (mesh_fs_ensure_directory (bin, &error));
          g_assert_no_error (error);
#ifdef G_OS_WIN32
          g_autofree gchar *jpenable = g_build_filename (bin, "jpenable.exe", NULL);
#else
          g_autofree gchar *jpenable = g_build_filename (bin, "jpenable", NULL);
#endif
          copy_profiler_fixture (jpenable);
          g_autofree gchar *launcher = g_build_filename (bin, "jprofiler", NULL);
          g_autofree gchar *agent = g_build_filename (bin, "agent.jar", NULL);
          g_assert_true (g_file_set_contents (launcher, "", 0, &error));
          g_assert_true (g_file_set_contents (agent, "", 0, &error));
          g_assert_no_error (error);
          g_assert_true (mesh_settings_set (settings, "JProfilerPath", g_variant_new_string (root), &error));
          g_assert_true (mesh_settings_set (settings, "JProfilerPort", g_variant_new_int32 (42043), &error));
          g_assert_true (mesh_settings_reload (settings, &error));
          g_assert_no_error (error);
          profiler = mesh_jprofiler_new (settings);
          profile.message = "Listening on port: 42043";
        }
      else
        {
#ifdef G_OS_WIN32
          g_autofree gchar *path = g_build_filename (root, "visualvm.exe", NULL);
#else
          g_autofree gchar *path = g_build_filename (root, "visualvm", NULL);
#endif
          if (mode == JVISUALVM)
            copy_profiler_fixture (path);
          g_assert_true (mesh_settings_set (settings, "JVisualVMPath", g_variant_new_string (path), &error));
          g_assert_no_error (error);
          profiler = mesh_jvisualvm_new (settings);
          profile.message = mode == JVISUALVM ? "JVisualVM started" : "Invalid path to JVisualVM";
        }
      g_signal_connect (profiler, "ready-to-launch", G_CALLBACK (profiler_ready), &profile);
      g_signal_connect (profiler, "abort-launch", G_CALLBACK (profiler_aborted), &profile);
      g_assert_true (mesh_profiler_attach (profiler, launch, &error));
      g_assert_no_error (error);
    }
  g_signal_connect (launch, "request-progress", G_CALLBACK (requested), &run);
  g_signal_connect (launch, "finished", G_CALLBACK (finished), &run);
  g_assert_true (mesh_task_start (MESH_TASK (launch)));
  g_main_loop_run (loop);
  g_assert_cmpint (run.ready, ==, mode == NORMAL || mode == ABORT);
  g_assert_cmpint (profile.ready, ==, mode == JVISUALVM || mode == JPROFILER);
  g_assert_cmpint (profile.aborted, ==, mode == PROFILER_FAILURE);
  g_assert_true (run.requested);
  g_assert_true (((TestInstance *) instance)->online);
  g_assert_null (mesh_instance_launch_task (instance));
  g_assert_false (mesh_instance_has_crashed (instance));
  g_assert_cmpint (mesh_instance_last_launch (instance), >, 0);
  g_assert_cmpint (mesh_launch_task_pid (launch), ==, -1);
  g_autoptr (GPtrArray) snapshots = mesh_task_steps (MESH_TASK (launch));
  g_assert_cmpuint (snapshots->len, >=, 5);

  g_autofree gchar *log = mesh_log_model_to_text (mesh_launch_task_log_model (launch));
  if (check_java)
    {
      if (!strstr (log, "Java is version "))
        g_test_message ("%s", log);
      g_assert_nonnull (strstr (log, "Java is version "));
      g_autofree gchar *resolved_java = mesh_fs_resolve_executable (java);
      g_assert_nonnull (resolved_java);
      g_autoptr (GFile) executable = g_file_new_for_path (resolved_java);
      g_autoptr (GFileInfo) info = g_file_query_info (executable, "time::modified,time::modified-usec", G_FILE_QUERY_INFO_NONE, NULL, &error);
      g_assert_no_error (error);
      g_autoptr (GDateTime) modified = g_file_info_get_modification_date_time (info);
      g_assert_nonnull (modified);
      gint64 timestamp = g_date_time_to_unix (modified) * 1000 + g_date_time_get_microsecond (modified) / 1000;
      g_assert_cmpint (mesh_instance_setting_integer (instance, "JavaTimestamp"), ==, timestamp);
    }
  g_assert_nonnull (strstr (log, "Preparation\n"));
  g_assert_nonnull (strstr (log, "hook pre\n"));
  if (mode == ABORT || mode == PROFILER_FAILURE)
    {
      g_assert_cmpint (mesh_task_state (MESH_TASK (launch)), ==, MESH_TASK_ABORTED);
      g_assert_null (strstr (log, "hook post\n"));
    }
  else
    {
      g_assert_cmpint (mesh_task_state (MESH_TASK (launch)), ==, MESH_TASK_SUCCEEDED);
      g_assert_nonnull (strstr (log, "hello [redacted]\n"));
      g_assert_null (strstr (log, "SECRET"));
      g_assert_nonnull (strstr (log, "hook post\n"));
      GListModel *lines = mesh_log_model_items (mesh_launch_task_log_model (launch));
      gboolean marker_found = FALSE;
      for (guint i = 0; i < g_list_model_get_n_items (lines); ++i)
        {
          g_autoptr (MeshLogLine) line = g_list_model_get_item (lines, i);
          if (g_str_equal (mesh_log_line_text (line), "hello [redacted]"))
            {
              g_assert_cmpint (mesh_log_line_level (line), ==, MESH_LOG_WARNING);
              marker_found = TRUE;
            }
        }
      g_assert_true (marker_found);
    }
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

static void
success (void)
{
  pipeline (NORMAL);
}
static void
aborted (void)
{
  pipeline (ABORT);
}

static void
profile_jvisualvm (void)
{
  pipeline (JVISUALVM);
}

static void
profile_jprofiler (void)
{
  pipeline (JPROFILER);
}

static void
profile_failure (void)
{
  pipeline (PROFILER_FAILURE);
}

static void
mcedit_world (void)
{
  g_autoptr (GError) error = NULL;
  g_assert_false (mesh_mcedit_check ("", &error));
  g_assert_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT);
#if defined(__linux__) || defined(__FreeBSD__)
  g_clear_error (&error);
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-mcedit-XXXXXX", &error);
  g_assert_no_error (error);
  g_autofree gchar *world = g_build_filename (root, "world with spaces", NULL);
  g_assert_true (mesh_fs_ensure_directory (world, &error));
  g_assert_no_error (error);
  g_autofree gchar *program = g_build_filename (root, "mcedit.sh", NULL);
  const gchar script[] = "#!/bin/sh\n[ \"$#\" -eq 1 ] && [ -d \"$1\" ] && mkdir \"$1/opened\"\n";
  g_assert_true (g_file_set_contents (program, script, -1, &error));
  g_assert_no_error (error);
  g_assert_cmpint (g_chmod (program, 0700), ==, 0);
  g_autoptr (MeshSettings) settings = mesh_settings_new ();
  mesh_mcedit_register_settings (settings);
  g_assert_true (mesh_settings_set (settings, "MCEditPath", g_variant_new_string (root), &error));
  g_assert_no_error (error);
  g_assert_true (mesh_mcedit_open_world (settings, world, &error));
  g_assert_no_error (error);
  g_autofree gchar *opened = g_build_filename (world, "opened", NULL);
  const gint64 deadline = g_get_monotonic_time () + 5 * G_TIME_SPAN_SECOND;
  while (!g_file_test (opened, G_FILE_TEST_IS_DIR) && g_get_monotonic_time () < deadline)
    g_usleep (10000);
  g_assert_true (g_file_test (opened, G_FILE_TEST_IS_DIR));
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
#endif
}

gint
main (gint argc, gchar **argv)
{
  if (argc == 3 && g_str_equal (argv[1], "--openpid"))
    return g_ascii_strtoll (argv[2], NULL, 10) > 0 ? 0 : 5;
  if (argc == 6 && g_str_equal (argv[1], "-d"))
    return g_ascii_strtoll (argv[2], NULL, 10) > 0 && g_str_equal (argv[3], "--gui") &&
                   g_str_equal (argv[4], "-p") && g_str_equal (argv[5], "42043")
               ? 0
               : 5;
  if (argc == 2 && g_str_equal (argv[1], "--game-fixture"))
    {
      gchar line[64];
      if (!fgets (line, sizeof (line), stdin) || g_strcmp0 (line, "setup\n") != 0 ||
          !fgets (line, sizeof (line), stdin) || g_strcmp0 (line, "launch\n") != 0)
        return 3;
      puts ("!![Warning]!hello SECRET");
      return 0;
    }
  if (argc == 3 && g_str_equal (argv[1], "--command-hook"))
    {
      g_print ("hook %s\n", argv[2]);
      return 0;
    }
  test_executable = g_canonicalize_filename (argv[0], NULL);
#ifdef G_OS_WIN32
  g_strdelimit (test_executable, "\\", '/');
#endif
  g_test_init (&argc, &argv, NULL);
  g_test_add_func ("/launch/success", success);
  g_test_add_func ("/launch/aborted", aborted);
  g_test_add_func ("/launch/profiler/jvisualvm", profile_jvisualvm);
  g_test_add_func ("/launch/profiler/jprofiler", profile_jprofiler);
  g_test_add_func ("/launch/profiler/invalid-tool", profile_failure);
  g_test_add_func ("/launch/external-tool/mcedit", mcedit_world);
  const gint status = g_test_run ();
  g_free (test_executable);
  return status;
}
