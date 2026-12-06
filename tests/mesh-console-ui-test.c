#include <adwaita.h>
#include <stdio.h>

#include "mesh-launch-task.h"
#include "mesh-minecraft-instance.h"
#include "mesh-pages.h"
#include "mesh-pre-launch-command.h"

typedef struct
{
  gchar *root;
  MeshSettings *settings;
  MeshInstanceList *list;
  MeshInstance *instance;
} Fixture;

static gboolean display_available;
static const gchar *test_executable;

static void
put (const gchar *root, const gchar *relative, const gchar *contents)
{
  g_autofree gchar *path = g_build_filename (root, relative, NULL);
  g_autoptr (GBytes) bytes = g_bytes_new_static (contents, strlen (contents));
  g_autoptr (GError) error = NULL;
  g_assert_true (mesh_fs_write (path, bytes, &error));
  g_assert_no_error (error);
}

static void
setup (Fixture *f, gconstpointer data)
{
  (void) data;
  if (!display_available)
    return;
  g_autoptr (GError) error = NULL;
  f->root = g_dir_make_tmp ("meshmc-console-test-XXXXXX", &error);
  g_assert_no_error (error);
  g_autofree gchar *instances = g_build_filename (f->root, "instances", NULL);
  g_autofree gchar *groups = g_build_filename (f->root, "groups.json", NULL);
  put (instances, "example/instance.cfg", "InstanceType=OneSix\nname=Example\n");
  put (instances, "example/mmc-pack.json",
       "{\"formatVersion\":1,\"components\":[{\"uid\":\"net.minecraft\",\"version\":\"1.20.1\"}]}");
  f->settings = mesh_settings_new ();
  mesh_settings_register_key (f->settings, "ConsoleMaxLines", g_variant_new_int32 (100000));
  mesh_settings_register_key (f->settings, "ConsoleOverflowStop", g_variant_new_boolean (TRUE));
  MeshInstanceProvider provider = mesh_minecraft_instance_provider (f->root, NULL);
  f->list = mesh_instance_list_new (f->settings, instances, groups, &provider, &error);
  g_assert_no_error (error);
  f->instance = mesh_instance_list_find (f->list, "example");
  g_assert_nonnull (f->instance);
}

static void
teardown (Fixture *f, gconstpointer data)
{
  (void) data;
  if (!f->root)
    return;
  g_clear_object (&f->instance);
  g_clear_object (&f->list);
  g_clear_object (&f->settings);
  g_autoptr (GError) error = NULL;
  g_assert_true (mesh_fs_remove (f->root, &error));
  g_assert_no_error (error);
  g_free (f->root);
}

static gboolean
requires_display (void)
{
  if (display_available)
    return TRUE;
  g_test_skip ("GTK display unavailable");
  return FALSE;
}

static void
write_history (Fixture *f, const gchar *contents)
{
  put (mesh_instance_path (f->instance, MESH_INSTANCE_LOG_ROOT), "logs/latest.log", contents);
}

static MeshLogModel *
page_log (GtkWidget *page)
{
  return mesh_log_view_model (gtk_widget_get_first_child (page));
}

static void
assert_contents (MeshLogModel *log, const gchar *expected)
{
  g_assert_nonnull (log);
  g_autofree gchar *text = mesh_log_model_to_text (log);
  g_assert_cmpstr (text, ==, expected);
}

static void
visibility (Fixture *f, gconstpointer data)
{
  if (!requires_display ())
    return;
  gboolean played = GPOINTER_TO_INT (data);
  if (played)
    {
      g_autoptr (GError) error = NULL;
      g_assert_true (mesh_instance_set_last_launch (f->instance, 100, &error));
      g_assert_no_error (error);
    }
  MeshPageSpec spec = mesh_log_page_new (f->instance, f->settings, NULL, NULL, NULL);
  g_autoptr (GtkWidget) page = g_object_ref_sink (spec.content);
  g_assert_cmpint (spec.should_display (page), ==, played);
  g_assert_null (page_log (page));
}

static void
restored_text (Fixture *f, gconstpointer data)
{
  (void) data;
  if (!requires_display ())
    return;
  write_history (f, "[12:00:00] [main/WARN] detail  \r\n\r\n\tstack\t\r\ninvalid \xff\n");
  MeshPageSpec spec = mesh_log_page_new (f->instance, f->settings, NULL, NULL, NULL);
  g_autoptr (GtkWidget) page = g_object_ref_sink (spec.content);
  MeshLogModel *log = page_log (page);
  assert_contents (log, "[12:00:00] [main/WARN] detail  \n\n\tstack\t\ninvalid �\n");
  g_autoptr (MeshLogLine) warning = g_list_model_get_item (mesh_log_model_items (log), 0);
  g_assert_cmpint (mesh_log_line_level (warning), ==, MESH_LOG_WARNING);
  g_assert_true (spec.should_display (page));
}

static void
restored_tail (Fixture *f, gconstpointer data)
{
  (void) data;
  if (!requires_display ())
    return;
  g_autofree gchar *truncated = g_strnfill (1024 * 1024 + 100, 'x');
  g_autofree gchar *history = g_strconcat (truncated, "\ncomplete\nlast\n", NULL);
  write_history (f, history);
  MeshPageSpec spec = mesh_log_page_new (f->instance, f->settings, NULL, NULL, NULL);
  g_autoptr (GtkWidget) page = g_object_ref_sink (spec.content);
  assert_contents (page_log (page), "complete\nlast\n");
}

static void
history_limits (Fixture *f, gconstpointer data)
{
  if (!requires_display ())
    return;
  gboolean stop = GPOINTER_TO_INT (data);
  g_autoptr (GError) error = NULL;
  g_assert_true (mesh_settings_set (f->settings, "ConsoleMaxLines", g_variant_new_int32 (2), &error));
  g_assert_true (mesh_settings_set (f->settings, "ConsoleOverflowStop", g_variant_new_boolean (stop), &error));
  g_assert_no_error (error);
  write_history (f, "first\nsecond\nthird\n");
  MeshPageSpec spec = mesh_log_page_new (f->instance, f->settings, NULL, NULL, NULL);
  g_autoptr (GtkWidget) page = g_object_ref_sink (spec.content);
  assert_contents (page_log (page), "second\nthird\n");

  g_autoptr (MeshLaunchTask) launch = mesh_launch_task_new (f->instance);
  MeshLogModel *live = mesh_launch_task_log_model (launch);
  g_assert_cmpuint (mesh_log_model_limit (live), ==, 2);
  mesh_instance_set_launch_task (f->instance, launch);
  g_assert_true (page_log (page) == live);
  mesh_log_model_append (live, MESH_LOG_MESSAGE, "first");
  mesh_log_model_append (live, MESH_LOG_MESSAGE, "second");
  mesh_log_model_append (live, MESH_LOG_MESSAGE, "third");
  mesh_instance_set_launch_task (f->instance, NULL);
  if (stop)
    {
      g_assert_cmpuint (g_list_model_get_n_items (mesh_log_model_items (live)), ==, 2);
      g_autoptr (MeshLogLine) last = g_list_model_get_item (mesh_log_model_items (live), 1);
      g_assert_cmpint (mesh_log_line_level (last), ==, MESH_LOG_FATAL);
    }
  else
    assert_contents (live, "second\nthird\n");
  g_assert_true (spec.should_display (page));
}

static void
launch_finished (MeshTask *task, GMainLoop *loop)
{
  (void) task;
  g_main_loop_quit (loop);
}

static void
after_process_exit (Fixture *f, gconstpointer data)
{
  if (!requires_display ())
    return;
  gboolean crash = GPOINTER_TO_INT (data);
  write_history (f, "previous session\n");
  MeshPageSpec spec = mesh_log_page_new (f->instance, f->settings, NULL, NULL, NULL);
  g_autoptr (GtkWidget) page = g_object_ref_sink (spec.content);
  assert_contents (page_log (page), "previous session\n");

  g_autoptr (MeshLaunchTask) launch = mesh_launch_task_new (f->instance);
  const gchar *argv[] = { test_executable, "--console-fixture", crash ? "7" : "0", NULL };
  g_autoptr (MeshLaunchStep) process = mesh_launch_game_process_new (&(MeshLaunchProcessOptions){
      .argv = argv,
      .working_directory = f->root,
  });
  g_assert_true (mesh_launch_task_append (launch, process));
  g_autoptr (GMainLoop) loop = g_main_loop_new (NULL, FALSE);
  g_signal_connect (launch, "finished", G_CALLBACK (launch_finished), loop);
  g_assert_true (mesh_task_start (MESH_TASK (launch)));
  if (mesh_task_state (MESH_TASK (launch)) == MESH_TASK_RUNNING)
    g_main_loop_run (loop);
  g_assert_cmpint (mesh_task_state (MESH_TASK (launch)), ==, crash ? MESH_TASK_FAILED : MESH_TASK_SUCCEEDED);
  g_assert_cmpint (mesh_instance_has_crashed (f->instance), ==, crash);
  g_assert_false (mesh_instance_is_running (f->instance));
  g_assert_null (mesh_instance_launch_task (f->instance));
  g_assert_cmpint (mesh_instance_last_launch (f->instance), >, 0);
  g_assert_true (spec.should_display (page));
  MeshLogModel *live = mesh_launch_task_log_model (launch);
  g_assert_true (page_log (page) == live);
  g_autofree gchar *text = mesh_log_model_to_text (live);
  g_assert_nonnull (strstr (text, "last stdout line"));
  g_assert_nonnull (strstr (text, "last stderr line"));
  g_assert_null (strstr (text, "previous session"));
  if (crash)
    g_assert_nonnull (strstr (text, "Minecraft failed with code 7"));
  mesh_log_model_clear (live);
  g_assert_true (spec.should_display (page));
}

int
main (int argc, char **argv)
{
  if (argc == 3 && g_str_equal (argv[1], "--console-fixture"))
    {
      fputs ("last stdout line", stdout);
      fputs ("last stderr line", stderr);
      return g_str_equal (argv[2], "7") ? 7 : 0;
    }
  g_autofree gchar *executable = g_canonicalize_filename (argv[0], NULL);
  test_executable = executable;
  g_test_init (&argc, &argv, NULL);
  display_available = gtk_init_check ();
  if (g_getenv ("MESHMC_TEST_REQUIRE_DISPLAY"))
    g_assert_true (display_available);
  if (display_available)
    adw_init ();
  g_test_add ("/console-ui/fresh-instance", Fixture, NULL, setup, visibility, teardown);
  g_test_add ("/console-ui/previous-launch-without-file", Fixture, GINT_TO_POINTER (TRUE), setup, visibility, teardown);
  g_test_add ("/console-ui/restore/text-and-levels", Fixture, NULL, setup, restored_text, teardown);
  g_test_add ("/console-ui/restore/tail", Fixture, NULL, setup, restored_tail, teardown);
  g_test_add ("/console-ui/limits/rotate", Fixture, NULL, setup, history_limits, teardown);
  g_test_add ("/console-ui/limits/stop", Fixture, GINT_TO_POINTER (TRUE), setup, history_limits, teardown);
  g_test_add ("/console-ui/after-process/success", Fixture, NULL, setup, after_process_exit, teardown);
  g_test_add ("/console-ui/after-process/failure", Fixture, GINT_TO_POINTER (TRUE), setup, after_process_exit, teardown);
  return g_test_run ();
}
