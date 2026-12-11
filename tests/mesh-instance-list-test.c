#include "mesh-instance-copy-task.h"
#include "mesh-instance-shortcuts.h"
#include "mesh-instance-view-api.h"
#include "mesh-minecraft-instance.h"
#include <glib/gstdio.h>

typedef struct
{
  gchar *root, *primary, *extra, *groups;
  MeshInstanceList *list;
} Fixture;

static void
put (const gchar *root, const gchar *relative, const gchar *text)
{
  g_autofree gchar *path = g_build_filename (root, relative, NULL);
  g_autoptr (GBytes) bytes = g_bytes_new_static (text, strlen (text));
  g_autoptr (GError) error = NULL;
  g_assert_true (mesh_fs_write (path, bytes, &error));
  g_assert_no_error (error);
}

static void
write_instance (const gchar *root, const gchar *id, const gchar *name)
{
  g_autofree gchar *folder = g_build_filename (root, id, NULL);
  g_autofree gchar *config = g_strdup_printf ("InstanceType=OneSix\nname=%s\n", name);
  put (folder, "instance.cfg", config);
  put (folder, "mmc-pack.json", "{\"formatVersion\":1,\"components\":[]}");
}

static void
setup (Fixture *f, gconstpointer data)
{
  (void) data;
  g_autoptr (GError) error = NULL;
  f->root = g_dir_make_tmp ("meshmc-instance-list-XXXXXX", &error);
  g_assert_no_error (error);
  f->primary = g_build_filename (f->root, "instances", NULL);
  f->extra = g_build_filename (f->root, "extra", NULL);
  f->groups = g_build_filename (f->root, "groups.json", NULL);
  write_instance (f->primary, "test", "Primary");
  write_instance (f->extra, "test", "Secondary");
  write_instance (f->extra, "only-extra", "Extra");
  MeshInstanceProvider provider = mesh_minecraft_instance_provider (f->root, NULL);
  f->list = mesh_instance_list_new (NULL, f->primary, f->groups, &provider, &error);
  g_assert_no_error (error);
  g_assert_nonnull (f->list);
}

static void
teardown (Fixture *f, gconstpointer data)
{
  (void) data;
  g_clear_object (&f->list);
  g_autoptr (GError) error = NULL;
  g_assert_true (mesh_fs_remove (f->root, &error));
  g_assert_no_error (error);
  g_free (f->groups);
  g_free (f->extra);
  g_free (f->primary);
  g_free (f->root);
}

static void
root_settings_codec (void)
{
  const gchar *expected[] = { "A folder", "D:\\Minecraft\\Instances", "Oyun \"yedek\"", NULL };
  g_autofree gchar *serialized = mesh_instance_list_encode_roots (expected);
  g_auto (GStrv) restored = mesh_instance_list_decode_roots (serialized);
  g_assert_true (g_strv_equal ((const gchar *const *) restored, expected));
  g_auto (GStrv) partial = mesh_instance_list_decode_roots ("[\"valid\",null,42,\"\",\"another\"]");
  g_assert_true (g_strv_equal ((const gchar *const *) partial, (const gchar *[]){ "valid", "another", NULL }));
  g_auto (GStrv) invalid = mesh_instance_list_decode_roots ("{\"root\":\"not an array\"}");
  g_assert_null (invalid[0]);
}

static void
root_precedence (Fixture *f, gconstpointer data)
{
  (void) data;
  g_autoptr (GError) error = NULL;
  g_autoptr (MeshInstance) original = mesh_instance_list_find (f->list, "test");
  g_assert_true (mesh_instance_list_set_roots (f->list, f->primary,
                                               (const gchar *[]){ f->extra, f->primary, f->extra, NULL }, &error));
  g_assert_no_error (error);
  g_assert_cmpuint (mesh_instance_list_roots (f->list)->len, ==, 2);
  g_assert_cmpuint (g_list_model_get_n_items (mesh_instance_list_model (f->list)), ==, 2);
  g_autoptr (MeshInstance) retained = mesh_instance_list_find (f->list, "test");
  g_assert_true (retained == original);
  g_autofree gchar *extra_path = g_build_filename (f->extra, "only-extra", NULL);
  g_autoptr (MeshInstance) extra = mesh_instance_list_find (f->list, "only-extra");
  g_assert_nonnull (extra);
  g_assert_cmpstr (mesh_instance_root (extra), ==, extra_path);
  g_assert_true (mesh_instance_list_set_roots (f->list, f->extra, NULL, &error));
  g_assert_no_error (error);
  g_assert_cmpint (mesh_instance_status (original), ==, MESH_INSTANCE_GONE);
  g_autoptr (MeshInstance) replacement = mesh_instance_list_find (f->list, "test");
  g_assert_nonnull (replacement);
  g_autofree gchar *name = mesh_instance_name (replacement);
  g_assert_cmpstr (name, ==, "Secondary");
}

static void
groups_migrate (Fixture *f, gconstpointer data)
{
  (void) data;
  put (f->primary, "instgroups.json",
       "{\"formatVersion\":\"1\",\"groups\":{\"Archive\":{\"hidden\":true,\"instances\":[\"test\"]}}}");
  g_autoptr (GError) error = NULL;
  g_assert_true (mesh_instance_list_reload (f->list, &error));
  g_assert_no_error (error);
  g_assert_cmpstr (mesh_instance_list_group (f->list, "test"), ==, "Archive");
  g_assert_true (mesh_instance_list_is_group_collapsed (f->list, "Archive"));
  g_assert_true (g_file_test (f->groups, G_FILE_TEST_IS_REGULAR));
  g_assert_true (mesh_instance_list_set_group_collapsed (f->list, "Archive", FALSE, &error));
  g_assert_true (mesh_instance_list_reload (f->list, &error));
  g_assert_no_error (error);
  g_assert_false (mesh_instance_list_is_group_collapsed (f->list, "Archive"));
}

static void
groups_remove (Fixture *f, gconstpointer data)
{
  (void) data;
  g_autoptr (GError) error = NULL;
  g_assert_true (mesh_instance_list_set_group (f->list, "test", "Archive", &error));
  g_assert_true (mesh_instance_list_set_group_collapsed (f->list, "Archive", TRUE, &error));
  g_assert_true (mesh_instance_list_remove_group (f->list, "Archive", &error));
  g_assert_true (mesh_instance_list_reload (f->list, &error));
  g_assert_no_error (error);
  g_assert_null (mesh_instance_list_group (f->list, "test"));
  g_assert_false (mesh_instance_list_is_group_collapsed (f->list, "Archive"));
  g_auto (GStrv) groups = mesh_instance_list_groups (f->list);
  g_assert_false (g_strv_contains ((const gchar *const *) groups, "Archive"));
  g_autoptr (MeshInstance) instance = mesh_instance_list_find (f->list, "test");
  g_assert_nonnull (instance);
}

static void
groups_failed_save (Fixture *f, gconstpointer data)
{
  (void) data;
  g_autoptr (GError) error = NULL;
  g_assert_true (mesh_instance_list_set_group (f->list, "test", "Original", &error));
  g_assert_true (mesh_fs_remove (f->groups, &error));
  g_assert_true (mesh_fs_ensure_directory (f->groups, &error));
  g_assert_no_error (error);
  g_assert_false (mesh_instance_list_set_group (f->list, "test", "New", &error));
  g_assert_nonnull (error);
  g_clear_error (&error);
  g_assert_cmpstr (mesh_instance_list_group (f->list, "test"), ==, "Original");
  g_auto (GStrv) groups = mesh_instance_list_groups (f->list);
  g_assert_false (g_strv_contains ((const gchar *const *) groups, "New"));
}

static void
selected (MeshInstanceList *list, const gchar *id, gchar **selection)
{
  g_autoptr (MeshInstance) instance = mesh_instance_list_find (list, id);
  g_assert_nonnull (instance);
  g_assert_null (*selection);
  *selection = g_strdup (id);
}

static void
commit_selects (Fixture *f, gconstpointer data)
{
  (void) data;
  g_autoptr (GError) error = NULL;
  g_assert_true (mesh_instance_list_set_roots (f->list, f->primary, (const gchar *[]){ f->extra, NULL }, &error));
  g_autofree gchar *stage = mesh_instance_list_prepare (f->list, f->extra, &error);
  g_assert_no_error (error);
  g_assert_nonnull (stage);
  write_instance (stage, ".", "Display name");
  g_autofree gchar *selection = NULL;
  gulong handler = g_signal_connect (f->list, "instance-selected", G_CALLBACK (selected), &selection);
  g_autofree gchar *id = mesh_instance_list_commit (f->list, stage, "test", "New group", &error);
  g_signal_handler_disconnect (f->list, handler);
  g_assert_no_error (error);
  g_assert_cmpstr (id, ==, "test1");
  g_assert_cmpstr (selection, ==, id);
  g_assert_cmpstr (mesh_instance_list_group (f->list, id), ==, "New group");
  g_assert_false (g_file_test (stage, G_FILE_TEST_EXISTS));
  g_autoptr (MeshInstance) instance = mesh_instance_list_find (f->list, id);
  g_autofree gchar *expected = g_build_filename (f->extra, "test1", NULL);
  g_assert_cmpstr (mesh_instance_root (instance), ==, expected);
}

static void
commit_rollback (Fixture *f, gconstpointer data)
{
  (void) data;
  g_autoptr (GError) error = NULL;
  g_assert_true (mesh_fs_ensure_directory (f->groups, &error));
  g_autofree gchar *stage = mesh_instance_list_prepare (f->list, NULL, &error);
  g_assert_no_error (error);
  g_assert_nonnull (stage);
  write_instance (stage, ".", "Rollback");
  g_autofree gchar *id = mesh_instance_list_commit (f->list, stage, "new", "Temporary", &error);
  g_assert_null (id);
  g_assert_nonnull (error);
  g_clear_error (&error);
  g_assert_true (g_file_test (stage, G_FILE_TEST_IS_DIR));
  g_autofree gchar *target = g_build_filename (f->primary, "new", NULL);
  g_assert_false (g_file_test (target, G_FILE_TEST_EXISTS));
  g_auto (GStrv) groups = mesh_instance_list_groups (f->list);
  g_assert_false (g_strv_contains ((const gchar *const *) groups, "Temporary"));
  g_assert_true (mesh_instance_list_discard (f->list, stage, &error));
  g_assert_no_error (error);
}

static void
staging_only (Fixture *f, gconstpointer data)
{
  (void) data;
  g_autoptr (GError) error = NULL;
  g_autofree gchar *stage = mesh_instance_list_prepare (f->list, f->extra, &error);
  g_assert_null (stage);
  g_assert_error (error, G_IO_ERROR, G_IO_ERROR_NOT_DIRECTORY);
  g_clear_error (&error);
  g_autofree gchar *instance = g_build_filename (f->primary, "test", NULL);
  g_assert_false (mesh_instance_list_discard (f->list, instance, &error));
  g_assert_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT);
  g_clear_error (&error);
  g_assert_true (g_file_test (instance, G_FILE_TEST_IS_DIR));
  stage = mesh_instance_list_prepare (f->list, NULL, &error);
  g_assert_no_error (error);
  g_assert_nonnull (stage);
  write_instance (stage, ".", "Staged");
  g_assert_true (mesh_instance_list_reload (f->list, &error));
  g_assert_cmpuint (g_list_model_get_n_items (mesh_instance_list_model (f->list)), ==, 1);
  g_assert_true (mesh_instance_list_discard (f->list, stage, &error));
  g_assert_no_error (error);
  g_assert_false (g_file_test (stage, G_FILE_TEST_EXISTS));
}

typedef struct
{
  GMainLoop *loop;
  gchar *id;
  GError *error;
} Result;

static void
finished (GObject *source, GAsyncResult *result, gpointer data)
{
  Result *state = data;
  state->id = mesh_instance_list_run_finish (MESH_INSTANCE_LIST (source), result, &state->error);
  g_main_loop_quit (state->loop);
}

static void
copy_instance (Fixture *f, gconstpointer data)
{
  gboolean keep = GPOINTER_TO_INT (data);
  g_autofree gchar *source = g_build_filename (f->primary, "test", NULL);
  put (source, "instance.cfg", "InstanceType=OneSix\nname=Primary\nlastLaunchTime=50\nlastTimePlayed=20\ntotalTimePlayed=300\n");
  put (source, ".minecraft/saves/World/level.dat", "world");
  put (source, ".minecraft/options.txt", "options");
  g_autoptr (MeshInstanceTask) task = mesh_instance_copy_task_new (source, keep, keep);
  mesh_instance_task_configure (task, &(MeshInstanceTaskOptions){ .name = "Copy", .icon = "gold", .group = "Copies" });
  g_autoptr (GMainLoop) loop = g_main_loop_new (NULL, FALSE);
  Result state = { .loop = loop };
  mesh_instance_list_run_async (f->list, task, NULL, finished, &state);
  g_main_loop_run (loop);
  g_autofree gchar *id = state.id;
  g_assert_no_error (state.error);
  g_assert_cmpstr (id, ==, "Copy");
  g_autoptr (MeshInstance) copy = mesh_instance_list_find (f->list, id);
  g_assert_nonnull (copy);
  g_assert_cmpint (mesh_instance_total_playtime (copy), ==, keep ? 300 : 0);
  g_assert_cmpint (mesh_instance_last_playtime (copy), ==, keep ? 20 : 0);
  g_autofree gchar *icon = mesh_instance_icon (copy);
  g_assert_cmpstr (icon, ==, "gold");
  g_assert_cmpstr (mesh_instance_list_group (f->list, id), ==, "Copies");
  g_autofree gchar *options = g_build_filename (mesh_instance_root (copy), ".minecraft", "options.txt", NULL);
  g_autofree gchar *world = g_build_filename (mesh_instance_root (copy), ".minecraft", "saves", "World", "level.dat", NULL);
  g_assert_true (g_file_test (options, G_FILE_TEST_IS_REGULAR));
  g_assert_cmpint (g_file_test (world, G_FILE_TEST_IS_REGULAR), ==, keep);
}

static void
cancel_before_copy (Fixture *f, gconstpointer data)
{
  (void) data;
  g_autofree gchar *source = g_build_filename (f->primary, "test", NULL);
  g_autoptr (MeshInstanceTask) task = mesh_instance_copy_task_new (source, TRUE, TRUE);
  mesh_instance_task_configure (task, &(MeshInstanceTaskOptions){ .name = "Cancelled", .icon = "default" });
  g_autoptr (GCancellable) cancel = g_cancellable_new ();
  g_cancellable_cancel (cancel);
  g_autoptr (GMainLoop) loop = g_main_loop_new (NULL, FALSE);
  Result state = { .loop = loop };
  mesh_instance_list_run_async (f->list, task, cancel, finished, &state);
  g_main_loop_run (loop);
  g_assert_null (state.id);
  g_assert_error (state.error, G_IO_ERROR, G_IO_ERROR_CANCELLED);
  g_clear_error (&state.error);
  g_assert_null (mesh_instance_task_options (task)->staging_path);
  g_assert_cmpuint (g_list_model_get_n_items (mesh_instance_list_model (f->list)), ==, 1);
}

static void
delete_busy (Fixture *f, gconstpointer data)
{
  gboolean running = GPOINTER_TO_INT (data);
  g_autoptr (MeshInstance) instance = mesh_instance_list_find (f->list, "test");
  g_assert_nonnull (instance);
  if (running)
    mesh_instance_set_running (instance, TRUE);
  else
    mesh_instance_set_applying_pack_update (instance, TRUE);
  g_autoptr (GError) error = NULL;
  g_assert_false (mesh_instance_list_delete (f->list, "test", &error));
  g_assert_error (error, G_IO_ERROR, G_IO_ERROR_BUSY);
  g_clear_error (&error);
  g_assert_true (g_file_test (mesh_instance_root (instance), G_FILE_TEST_IS_DIR));
  mesh_instance_set_running (instance, FALSE);
  mesh_instance_set_applying_pack_update (instance, FALSE);
  g_assert_true (mesh_instance_list_delete (f->list, "test", &error));
  g_assert_no_error (error);
  g_assert_cmpint (mesh_instance_status (instance), ==, MESH_INSTANCE_GONE);
  g_assert_cmpuint (g_list_model_get_n_items (mesh_instance_list_model (f->list)), ==, 0);
}

static void
sort_instances (Fixture *f, gconstpointer data)
{
  gboolean recent = GPOINTER_TO_INT (data);
  write_instance (f->primary, "ten", "Pack 10");
  write_instance (f->primary, "two", "pack 2");
  g_autoptr (GError) error = NULL;
  g_assert_true (mesh_instance_list_reload (f->list, &error));
  g_assert_true (mesh_instance_list_set_group (f->list, "test", "Z", &error));
  g_autoptr (MeshInstance) ten = mesh_instance_list_find (f->list, "ten");
  g_assert_nonnull (ten);
  g_assert_true (mesh_instance_set_last_launch (ten, 100, &error));
  g_assert_no_error (error);
  g_autoptr (GPtrArray) items = mesh_instance_proxy_model_sorted (f->list, recent);
  g_assert_cmpuint (items->len, ==, 3);
  g_assert_cmpstr (mesh_instance_id (items->pdata[0]), ==, recent ? "ten" : "two");
  g_assert_cmpstr (mesh_instance_id (items->pdata[1]), ==, recent ? "two" : "ten");
  g_assert_cmpstr (mesh_instance_id (items->pdata[2]), ==, "test");
}

static void
delete_owned_shortcuts (Fixture *f, gconstpointer data)
{
  (void) data;
  g_autofree gchar *cwd = g_get_current_dir ();
  g_assert_cmpint (g_chdir (f->root), ==, 0);
  g_autoptr (GError) error = NULL;
  g_autoptr (MeshInstance) instance = mesh_instance_list_find (f->list, "test");
  g_assert_nonnull (instance);
  const gchar *instance_root = mesh_instance_root (instance);
  g_autofree gchar *bundle = g_build_filename (f->root, "Fixture.app", NULL);
  g_autofree gchar *shortcut = g_build_filename (f->root, "Fixture.desktop", NULL);
  g_autofree gchar *edited = g_build_filename (f->root, "Edited.desktop", NULL);
  put (f->root, "Fixture.app/Contents/Info.plist", "metadata");
  put (f->root, "Fixture.app/Contents/MacOS/Fixture", "launcher");
  put (f->root, "Fixture.desktop", "launcher");
  put (f->root, "Edited.desktop", "before");
  const gchar *paths[] = { bundle, shortcut, edited };
  for (guint i = 0; i < G_N_ELEMENTS (paths); ++i)
    {
      g_assert_true (mesh_instance_shortcuts_record (instance_root, paths[i], &error));
      g_assert_no_error (error);
    }
  g_assert_cmpuint (mesh_instance_shortcuts_count (instance_root), ==, 3);
  g_assert_true (mesh_instance_shortcuts_record (instance_root, shortcut, &error));
  g_assert_no_error (error);
  g_assert_cmpuint (mesh_instance_shortcuts_count (instance_root), ==, 3);
  g_assert_false (mesh_instance_shortcuts_record (instance_root, f->root, &error));
  g_assert_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA);
  g_clear_error (&error);
  put (f->root, "Edited.desktop", "user changed it");
  g_assert_cmpuint (mesh_instance_shortcuts_count (instance_root), ==, 2);
  g_assert_true (mesh_instance_list_delete (f->list, "test", &error));
  g_assert_no_error (error);
  g_assert_false (g_file_test (bundle, G_FILE_TEST_EXISTS));
  g_assert_false (g_file_test (shortcut, G_FILE_TEST_EXISTS));
  g_autofree gchar *contents = NULL;
  g_assert_true (g_file_get_contents (edited, &contents, NULL, &error));
  g_assert_no_error (error);
  g_assert_cmpstr (contents, ==, "user changed it");
  g_assert_cmpuint (mesh_instance_shortcuts_count (instance_root), ==, 0);
  g_assert_cmpint (g_chdir (cwd), ==, 0);
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add_func ("/instance-list/root-settings-codec", root_settings_codec);
  g_test_add ("/instance-list/root-precedence", Fixture, NULL, setup, root_precedence, teardown);
  g_test_add ("/instance-list/groups/migrate", Fixture, NULL, setup, groups_migrate, teardown);
  g_test_add ("/instance-list/groups/remove", Fixture, NULL, setup, groups_remove, teardown);
  g_test_add ("/instance-list/groups/failed-save", Fixture, NULL, setup, groups_failed_save, teardown);
  g_test_add ("/instance-list/staging/commit-selects", Fixture, NULL, setup, commit_selects, teardown);
  g_test_add ("/instance-list/staging/commit-rollback", Fixture, NULL, setup, commit_rollback, teardown);
  g_test_add ("/instance-list/staging/hide-and-confine", Fixture, NULL, setup, staging_only, teardown);
  g_test_add ("/instance-list/copy/keep-worlds-and-time", Fixture, GINT_TO_POINTER (TRUE), setup, copy_instance, teardown);
  g_test_add ("/instance-list/copy/omit-worlds-and-time", Fixture, NULL, setup, copy_instance, teardown);
  g_test_add ("/instance-list/copy/cancel-before-staging", Fixture, NULL, setup, cancel_before_copy, teardown);
  g_test_add ("/instance-list/delete/update-in-progress", Fixture, NULL, setup, delete_busy, teardown);
  g_test_add ("/instance-list/delete/running", Fixture, GINT_TO_POINTER (TRUE), setup, delete_busy, teardown);
  g_test_add ("/instance-list/delete/owned-shortcuts", Fixture, NULL, setup, delete_owned_shortcuts, teardown);
  g_test_add ("/instance-list/sort/natural-name", Fixture, NULL, setup, sort_instances, teardown);
  g_test_add ("/instance-list/sort/last-launch", Fixture, GINT_TO_POINTER (TRUE), setup, sort_instances, teardown);
  return g_test_run ();
}
