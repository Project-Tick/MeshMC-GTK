#include "mesh-ini-file.h"
#include "mesh-ini-settings-object.h"
#include "mesh-null-instance.h"
#include "mesh-override-setting.h"
#include "mesh-passthrough-setting.h"

static void
test_escape (void)
{
  const gchar *samples[] = {
    "/abc/def/ghi/jkl",
    "C:\\Program files\\terrible\\name\\of something\\",
    "Lorem ipsum dolor sit amet.",
    "Lorem\n\t\n\\n\\tAAZ\nipsum dolor\n\nsit amet.",
    "\"\n\n\"",
    "some data#something",
  };
  for (guint i = 0; i < G_N_ELEMENTS (samples); ++i)
    {
      g_autofree gchar *escaped = mesh_ini_escape (samples[i]);
      g_autofree gchar *plain = mesh_ini_unescape (escaped);
      g_assert_cmpstr (plain, ==, samples[i]);
    }
}

static void
test_parse (void)
{
  const gchar input[] = "\357\273\277#	comment\n"
                        "name = first\r\nname=Türkçe\\#instance # trailing comment\n"
                        "path=C:\\\\files\\\\\n"
                        "winpath=C:\\\\files\\\\#comment\n"
                        "other=first\\tline\\nsecond line\n";
  g_autoptr (GBytes) bytes = g_bytes_new_static (input, sizeof (input) - 1);
  g_autoptr (GError) error = NULL;
  g_autoptr (GHashTable) values = mesh_ini_parse (bytes, &error);
  g_assert_no_error (error);
  g_assert_cmpstr (g_hash_table_lookup (values, "name"), ==, "Türkçe#instance");
  g_assert_cmpstr (g_hash_table_lookup (values, "path"), ==, "C:\\files\\");
  g_assert_cmpstr (g_hash_table_lookup (values, "winpath"), ==, "C:\\files\\");
  g_assert_cmpstr (g_hash_table_lookup (values, "other"), ==, "first\tline\nsecond line");
}

static void
assert_value (MeshSettings *store, const gchar *key, const gchar *expected)
{
  g_autoptr (GVariant) value = mesh_settings_get (store, key);
  g_assert_nonnull (value);
  g_assert_cmpstr (g_variant_get_string (value, NULL), ==, expected);
}

static void
test_settings (void)
{
  g_autoptr (GError) error = NULL;
  g_autofree gchar *folder = g_dir_make_tmp ("meshmc-settings-test-XXXXXX", &error);
  g_assert_no_error (error);
  g_autofree gchar *path = g_build_filename (folder, "instance.cfg", NULL);
  g_assert_true (g_file_set_contents (path, "ShowConsoleOld=old\nunknown=keep\n", -1, &error));
  g_assert_no_error (error);
  g_autoptr (MeshSettings) global = mesh_settings_new ();
  g_autoptr (MeshSettings) instance = mesh_ini_settings_new (path, &error);
  g_assert_no_error (error);

  const gchar *aliases[] = { "ShowConsole", "ShowConsoleOld", NULL };
  MeshSetting *console = mesh_settings_register (global, aliases, g_variant_new_string ("default"));
  MeshSetting *limit = mesh_settings_register_key (global, "Limit", g_variant_new_string ("limit-default"));
  MeshSetting *gate = mesh_settings_register_key (instance, "Override", g_variant_new_boolean (FALSE));
  g_assert_nonnull (mesh_settings_register_override (instance, console, gate));
  g_assert_nonnull (mesh_settings_register_passthrough (instance, limit, NULL));
  g_assert_null (mesh_settings_register_key (instance, "Override", g_variant_new_boolean (FALSE)));
  assert_value (instance, "ShowConsole", "default");
  g_assert_true (mesh_settings_set (instance, "Override", g_variant_new_boolean (TRUE), &error));
  assert_value (instance, "ShowConsole", "old");
  g_assert_true (mesh_settings_set (instance, "Limit", g_variant_new_string ("new-limit"), &error));
  assert_value (global, "Limit", "new-limit");

  mesh_settings_suspend (instance);
  mesh_settings_suspend (instance);
  g_assert_true (mesh_settings_set (instance, "ShowConsole", g_variant_new_string ("local"), &error));
  g_assert_true (mesh_settings_resume (instance, &error));
  g_assert_no_error (error);
  g_autoptr (GHashTable) intermediate = mesh_ini_read (path, &error);
  g_assert_no_error (error);
  g_assert_cmpstr (g_hash_table_lookup (intermediate, "ShowConsoleOld"), ==, "old");
  g_assert_true (mesh_settings_resume (instance, &error));
  g_autoptr (GHashTable) stored = mesh_ini_read (path, &error);
  g_assert_no_error (error);
  g_assert_false (g_hash_table_contains (stored, "ShowConsoleOld"));
  g_assert_cmpstr (g_hash_table_lookup (stored, "ShowConsole"), ==, "local");
  g_assert_cmpstr (g_hash_table_lookup (stored, "unknown"), ==, "keep");
  g_assert_false (g_hash_table_contains (stored, "Limit"));

  g_assert_true (mesh_settings_reset (instance, "ShowConsole", &error));
  assert_value (instance, "ShowConsole", "default");
  g_assert_true (mesh_settings_reset (instance, "Limit", &error));
  assert_value (global, "Limit", "limit-default");
  mesh_settings_register_key (instance, "name", g_variant_new_string ("Default instance"));
  MeshInstanceSettings backend = mesh_settings_instance_backend (instance);
  g_autoptr (MeshInstance) model = mesh_null_instance_new (folder, &backend);
  g_assert_true (mesh_instance_set_setting (model, "name", g_variant_new_string ("Updated instance"), &error));
  g_assert_no_error (error);
  g_autofree gchar *name = mesh_instance_name (model);
  g_assert_cmpstr (name, ==, "Updated instance");
  g_assert_true (mesh_fs_remove (folder, &error));
  g_assert_no_error (error);
}

static void
test_link_rollback (void)
{
  g_autoptr (GError) error = NULL;
  g_autofree gchar *folder = g_dir_make_tmp ("meshmc-settings-rollback-XXXXXX", &error);
  g_assert_no_error (error);
  g_autofree gchar *global_path = g_build_filename (folder, "global.cfg", NULL);
  g_autofree gchar *instance_path = g_build_filename (folder, "instance.cfg", NULL);
  g_assert_true (g_file_set_contents (global_path, "Amount=parent\n", -1, &error));
  g_assert_true (g_file_set_contents (instance_path, "Override=true\nOldAmount=local\n", -1, &error));
  g_assert_no_error (error);
  g_autoptr (MeshSettings) global = mesh_ini_settings_new (global_path, &error);
  g_autoptr (MeshSettings) instance = mesh_ini_settings_new (instance_path, &error);
  g_assert_no_error (error);
  const gchar *aliases[] = { "Amount", "OldAmount", NULL };
  MeshSetting *amount = mesh_settings_register (global, aliases, NULL);
  MeshSetting *gate = mesh_settings_register_key (instance, "Override", NULL);
  g_assert_nonnull (mesh_settings_register_passthrough (instance, amount, gate));
  assert_value (instance, "Amount", "local");

  g_assert_true (mesh_fs_remove (global_path, &error));
  g_assert_true (mesh_fs_ensure_directory (global_path, &error));
  g_assert_no_error (error);
  g_assert_false (mesh_settings_set (instance, "Amount", g_variant_new_string ("replacement"), &error));
  g_assert_nonnull (error);
  g_clear_error (&error);
  assert_value (instance, "Amount", "local");
  assert_value (global, "Amount", "parent");
  g_autoptr (GHashTable) saved = mesh_ini_read (instance_path, &error);
  g_assert_no_error (error);
  g_assert_cmpstr (g_hash_table_lookup (saved, "OldAmount"), ==, "local");
  g_assert_false (g_hash_table_contains (saved, "Amount"));
  g_assert_true (mesh_fs_remove (folder, &error));
  g_assert_no_error (error);
}

static void
test_persisted_types (void)
{
  g_autoptr (GError) error = NULL;
  g_autofree gchar *folder = g_dir_make_tmp ("meshmc-settings-types-XXXXXX", &error);
  g_assert_no_error (error);
  g_autofree gchar *global_path = g_build_filename (folder, "meshmc.cfg", NULL);
  g_autofree gchar *instance_path = g_build_filename (folder, "instance.cfg", NULL);
  g_assert_true (g_file_set_contents (global_path,
                                      "MinMemoryAlloc=768\nMaxMemAlloc=6144\nShowConsole=true\nJavaTimestamp=1700000000123\n", -1, &error));
  g_assert_true (g_file_set_contents (instance_path, "OverrideMemory=true\nMaxMemoryAlloc=4096\n", -1, &error));
  g_assert_no_error (error);
  g_autoptr (MeshSettings) global = mesh_ini_settings_new (global_path, &error);
  g_autoptr (MeshSettings) instance = mesh_ini_settings_new (instance_path, &error);
  g_assert_no_error (error);
  const gchar *min_keys[] = { "MinMemAlloc", "MinMemoryAlloc", NULL };
  const gchar *max_keys[] = { "MaxMemAlloc", "MaxMemoryAlloc", NULL };
  MeshSetting *min = mesh_settings_register (global, min_keys, g_variant_new_int32 (512));
  MeshSetting *max = mesh_settings_register (global, max_keys, g_variant_new_int32 (1024));
  MeshSetting *override = mesh_settings_register_key (instance, "OverrideMemory", g_variant_new_boolean (FALSE));
  mesh_settings_register_key (global, "ShowConsole", g_variant_new_boolean (FALSE));
  mesh_settings_register_key (global, "JavaTimestamp", g_variant_new_int64 (0));
  mesh_settings_register_override (instance, min, override);
  mesh_settings_register_override (instance, max, override);
  g_autoptr (GVariant) global_min = mesh_settings_get (global, "MinMemAlloc");
  g_autoptr (GVariant) global_max = mesh_settings_get (global, "MaxMemAlloc");
  g_autoptr (GVariant) local_min = mesh_settings_get (instance, "MinMemAlloc");
  g_autoptr (GVariant) local_max = mesh_settings_get (instance, "MaxMemAlloc");
  g_autoptr (GVariant) console = mesh_settings_get (global, "ShowConsole");
  g_autoptr (GVariant) timestamp = mesh_settings_get (global, "JavaTimestamp");
  g_assert_cmpint (g_variant_get_int32 (global_min), ==, 768);
  g_assert_cmpint (g_variant_get_int32 (global_max), ==, 6144);
  g_assert_cmpint (g_variant_get_int32 (local_min), ==, 768);
  g_assert_cmpint (g_variant_get_int32 (local_max), ==, 4096);
  g_assert_true (g_variant_get_boolean (console));
  g_assert_cmpint (g_variant_get_int64 (timestamp), ==, G_GINT64_CONSTANT (1700000000123));

  g_assert_true (mesh_settings_set (global, "MaxMemAlloc", g_variant_new_int32 (8192), &error));
  g_assert_true (mesh_settings_reload (global, &error));
  g_assert_true (mesh_settings_set (instance, "OverrideMemory", g_variant_new_boolean (FALSE), &error));
  g_assert_true (mesh_settings_reload (instance, &error));
  g_clear_pointer (&local_max, g_variant_unref);
  local_max = mesh_settings_get (instance, "MaxMemAlloc");
  g_assert_cmpint (g_variant_get_int32 (local_max), ==, 8192);
  g_assert_no_error (error);
  g_assert_true (mesh_fs_remove (folder, &error));
  g_assert_no_error (error);
}

gint
main (gint argc, gchar **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add_func ("/settings/escape", test_escape);
  g_test_add_func ("/settings/parse", test_parse);
  g_test_add_func ("/settings/persisted-types", test_persisted_types);
  g_test_add_func ("/settings/linked-settings", test_settings);
  g_test_add_func ("/settings/rollback-linked-settings", test_link_rollback);
  return g_test_run ();
}
