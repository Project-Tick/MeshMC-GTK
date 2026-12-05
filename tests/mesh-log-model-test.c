#include "mesh-log-model.h"

static void
assert_text (MeshLogModel *log, const gchar *expected)
{
  g_autofree gchar *text = mesh_log_model_to_text (log);
  g_assert_cmpstr (text, ==, expected);
}

static void
ring_buffer (void)
{
  g_autoptr (MeshLogModel) log = mesh_log_model_new ();
  mesh_log_model_set_limit (log, 2, FALSE, NULL);
  mesh_log_model_append (log, MESH_LOG_DEBUG, "one");
  mesh_log_model_append (log, MESH_LOG_WARNING, "two");
  mesh_log_model_append (log, MESH_LOG_ERROR, "three");
  mesh_log_model_append (log, MESH_LOG_MESSAGE, "four");
  assert_text (log, "three\nfour\n");
  GListModel *items = mesh_log_model_items (log);
  g_assert_cmpuint (g_list_model_get_n_items (items), ==, 2);
  g_autoptr (MeshLogLine) first = g_list_model_get_item (items, 0);
  g_assert_cmpint (mesh_log_line_level (first), ==, MESH_LOG_ERROR);
}

static void
stop_on_overflow (void)
{
  g_autoptr (MeshLogModel) log = mesh_log_model_new ();
  mesh_log_model_set_limit (log, 2, TRUE, "Log is full");
  mesh_log_model_append (log, MESH_LOG_MESSAGE, "first");
  mesh_log_model_append (log, MESH_LOG_WARNING, "omitted");
  mesh_log_model_append (log, MESH_LOG_ERROR, "omitted again");
  assert_text (log, "first\nLog is full\n");
  g_autoptr (MeshLogLine) warning = g_list_model_get_item (mesh_log_model_items (log), 1);
  g_assert_cmpint (mesh_log_line_level (warning), ==, MESH_LOG_FATAL);
  mesh_log_model_clear (log);
  mesh_log_model_append (log, MESH_LOG_MESSAGE, "after clear");
  assert_text (log, "after clear\n");
}

static void
limit_changes_keep_latest (void)
{
  g_autoptr (MeshLogModel) log = mesh_log_model_new ();
  mesh_log_model_append (log, MESH_LOG_MESSAGE, "first");
  mesh_log_model_append (log, MESH_LOG_MESSAGE, "second");
  mesh_log_model_append (log, MESH_LOG_MESSAGE, "third");
  mesh_log_model_set_limit (log, 2, FALSE, NULL);
  assert_text (log, "second\nthird\n");
  mesh_log_model_set_limit (log, 3, FALSE, NULL);
  mesh_log_model_append (log, MESH_LOG_MESSAGE, "fourth");
  assert_text (log, "second\nthird\nfourth\n");
}

static void
suspend_and_resume (void)
{
  g_autoptr (MeshLogModel) log = mesh_log_model_new ();
  mesh_log_model_append (log, MESH_LOG_MESSAGE, "before");
  mesh_log_model_suspend (log, TRUE);
  mesh_log_model_append (log, MESH_LOG_ERROR, "invisible");
  assert_text (log, "before\n");
  mesh_log_model_suspend (log, FALSE);
  mesh_log_model_append (log, MESH_LOG_MESSAGE, "after");
  assert_text (log, "before\nafter\n");
}

static void
copy_text_preserves_blank_and_unicode (void)
{
  g_autoptr (MeshLogModel) log = mesh_log_model_new ();
  mesh_log_model_append (log, MESH_LOG_MESSAGE, "Oyun ✓");
  mesh_log_model_append (log, MESH_LOG_MESSAGE, "");
  mesh_log_model_append (log, MESH_LOG_MESSAGE, "  End  ");
  assert_text (log, "Oyun ✓\n\n  End  \n");
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add_func ("/log-model/ring-buffer", ring_buffer);
  g_test_add_func ("/log-model/stop-on-overflow", stop_on_overflow);
  g_test_add_func ("/log-model/limit-keeps-latest", limit_changes_keep_latest);
  g_test_add_func ("/log-model/suspend-and-resume", suspend_and_resume);
  g_test_add_func ("/log-model/copy-text", copy_text_preserves_blank_and_unicode);
  return g_test_run ();
}
