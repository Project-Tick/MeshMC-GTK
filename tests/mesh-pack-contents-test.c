#include "mesh-atl-pack-manifest.h"
#include "mesh-export-to-zip-task.h"
#include "mesh-file-ignore-proxy.h"
#include "mesh-file-system.h"
#include "mesh-flame-fingerprint.h"
#include "mesh-flame-pack-export-task.h"
#include "mesh-ftb-pack-fetch-task.h"
#include "mesh-icon-engine.h"
#include "mesh-icon-list.h"
#include "mesh-ini-file.h"
#include "mesh-instance-import-task.h"
#include "mesh-managed-pack-versions.h"
#include "mesh-mod-metadata-index.h"
#include "mesh-modrinth-pack-export-task.h"
#include "mesh-pack-contents.h"
#include "mesh-solder-pack-manifest.h"

static GPtrArray *
paths_from (const gchar *const *paths)
{
  GPtrArray *result = g_ptr_array_new ();
  for (; *paths; ++paths)
    g_ptr_array_add (result, (gpointer) *paths);
  return result;
}

static void
assert_paths (GPtrArray *actual, const gchar *const *expected)
{
  g_assert_nonnull (actual);
  guint count = 0;
  for (; expected[count]; ++count)
    {
      g_assert_cmpuint (count, <, actual->len);
      g_assert_cmpstr (actual->pdata[count], ==, expected[count]);
    }
  g_assert_cmpuint (actual->len, ==, count);
}

static void
round_trip (void)
{
  const struct
  {
    const gchar *input[4];
    const gchar *expected[3];
  } cases[] = {
    { { "mods/sodium.jar", "config/sodium.txt" }, { "config/sodium.txt", "mods/sodium.jar" } },
    { { "mods/b.jar", "mods/a.jar", "mods/b.jar" }, { "mods/a.jar", "mods/b.jar" } },
    { { "mods/ok.jar", "../escape.jar", "/etc/passwd" }, { "mods/ok.jar" } },
    { { NULL }, { NULL } },
  };
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-pack-XXXXXX", &error);
  g_assert_no_error (error);
  for (guint i = 0; i < G_N_ELEMENTS (cases); ++i)
    {
      g_autoptr (GPtrArray) input = paths_from (cases[i].input);
      g_assert_true (mesh_pack_contents_write (root, input, &error));
      g_assert_no_error (error);
      g_autoptr (GPtrArray) actual = mesh_pack_contents_read (root, &error);
      g_assert_no_error (error);
      assert_paths (actual, cases[i].expected);
    }
  g_assert_true (mesh_fs_remove (root, NULL));
}

static void
invalid_manifest (void)
{
  const gchar *invalid[] = {
    "{\"formatVersion\":2,\"paths\":[\"mods/sodium.jar\"]}",
    "{\"formatVersion\":1,\"paths\":",
    "{\"formatVersion\":1}",
  };
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-pack-XXXXXX", &error);
  g_assert_no_error (error);
  g_assert_null (mesh_pack_contents_read (root, &error));
  g_assert_nonnull (error);
  g_clear_error (&error);
  g_autofree gchar *path = mesh_pack_contents_path (root);
  for (guint i = 0; i < G_N_ELEMENTS (invalid); ++i)
    {
      g_assert_true (g_file_set_contents (path, invalid[i], -1, &error));
      g_assert_no_error (error);
      g_assert_null (mesh_pack_contents_read (root, &error));
      g_assert_nonnull (error);
      g_clear_error (&error);
    }
  g_assert_true (mesh_fs_remove (root, NULL));
}

static void
normalize (void)
{
  const gchar *valid[] = { "mods/sodium.jar", "mods\\sodium.jar", "./mods//sodium.jar", "config/../mods/sodium.jar" };
  const gchar *invalid[] = { "", ".", "../outside.jar", "mods/../../outside.jar", "/etc/passwd", "C:\\outside.jar" };
  for (guint i = 0; i < G_N_ELEMENTS (valid); ++i)
    {
      g_autofree gchar *normalized = mesh_pack_contents_normalize (valid[i]);
      g_assert_cmpstr (normalized, ==, "mods/sodium.jar");
    }
  for (guint i = 0; i < G_N_ELEMENTS (invalid); ++i)
    {
      g_autofree gchar *normalized = mesh_pack_contents_normalize (invalid[i]);
      g_assert_null (normalized);
    }
}

static void
stale (void)
{
  const struct
  {
    const gchar *previous[3];
    const gchar *incoming[3];
    const gchar *expected[3];
  } cases[] = {
    { { "mods/kept.jar", "mods/dropped.jar" }, { "mods/kept.jar" }, { "mods/dropped.jar", "mods/dropped.jar.disabled" } },
    { { "mods/pack.jar" }, { NULL }, { "mods/pack.jar", "mods/pack.jar.disabled" } },
    { { "mods/dropped.jar.disabled" }, { NULL }, { "mods/dropped.jar", "mods/dropped.jar.disabled" } },
    { { "mods/flipped.jar" }, { "mods/flipped.jar.disabled" }, { "mods/flipped.jar" } },
    { { "mods/flipped.jar.disabled" }, { "mods/flipped.jar" }, { "mods/flipped.jar.disabled" } },
    { { "mods/.disabled" }, { NULL }, { "mods/.disabled" } },
    { { "mods/a.jar", "config/a.txt" }, { "mods/a.jar", "config/a.txt" }, { NULL } },
    { { "mods\\a.jar" }, { "mods/a.jar" }, { NULL } },
  };
  for (guint i = 0; i < G_N_ELEMENTS (cases); ++i)
    {
      g_autoptr (GPtrArray) previous = paths_from (cases[i].previous);
      g_autoptr (GPtrArray) incoming = paths_from (cases[i].incoming);
      g_autoptr (GPtrArray) actual = mesh_pack_contents_stale (previous, incoming);
      assert_paths (actual, cases[i].expected);
    }
}

typedef struct
{
  GMainLoop *loop;
  GError *error;
  gboolean success;
} ImportResult;

static void
imported (GObject *source, GAsyncResult *result, gpointer data)
{
  ImportResult *state = data;
  state->success = mesh_instance_task_run_finish (MESH_INSTANCE_TASK (source), result, &state->error);
  g_main_loop_quit (state->loop);
}

static void
run_import_with_prompt (const gchar *archive, const gchar *stage, gboolean trust, MeshPackPromptFunc prompt, gpointer data, GError **error)
{
  const MeshInstanceImportOptions options = { .source = archive, .trusted_source = trust };
  g_autoptr (MeshInstanceTask) task = mesh_instance_import_task_new (&options);
  const MeshInstanceTaskOptions target = { .staging_path = stage, .name = "Fixture", .icon = "default" };
  mesh_instance_task_configure (task, &target);
  if (prompt)
    mesh_pack_set_prompt (task, prompt, data, NULL);
  g_autoptr (GMainLoop) loop = g_main_loop_new (NULL, FALSE);
  ImportResult state = { .loop = loop };
  mesh_instance_task_run_async (task, NULL, imported, &state);
  g_main_loop_run (loop);
  if (!state.success)
    {
      g_assert_nonnull (state.error);
      g_propagate_error (error, state.error);
    }
}

static void
run_import (const gchar *archive, const gchar *stage, gboolean trust, GError **error)
{
  run_import_with_prompt (archive, stage, trust, NULL, NULL, error);
}

static void
export_finished (MeshTask *task, GMainLoop *loop)
{
  (void) task;
  g_main_loop_quit (loop);
}

static gboolean
exclude_mods (const gchar *path, gpointer data)
{
  (void) data;
  return g_str_equal (path, "mods") || g_str_has_prefix (path, "mods/");
}

static void
put (const gchar *folder, const gchar *relative, const gchar *text)
{
  g_autofree gchar *path = g_build_filename (folder, relative, NULL);
  g_autoptr (GBytes) bytes = g_bytes_new_static (text, strlen (text));
  g_autoptr (GError) error = NULL;
  g_assert_true (mesh_fs_write (path, bytes, &error));
  g_assert_no_error (error);
}

static void
assert_contents (const gchar *folder, const gchar *relative, const gchar *expected)
{
  g_autofree gchar *path = g_build_filename (folder, relative, NULL);
  g_autofree gchar *text = NULL;
  g_autoptr (GError) error = NULL;
  g_assert_true (g_file_get_contents (path, &text, NULL, &error));
  g_assert_no_error (error);
  g_assert_cmpstr (text, ==, expected);
}

static void
export_selection_persistence (void)
{
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-export-selection-XXXXXX", &error);
  g_assert_no_error (error);
  put (root, "world/region/keep.mca", "kept");
  put (root, "world/region/other.mca", "blocked");
  put (root, "world/playerdata/player.dat", "blocked");
  put (root, "options.txt", "included");
  g_autoptr (MeshFileIgnore) filter = mesh_file_ignore_new (root);
  g_assert_true (mesh_file_ignore_set_state (filter, "world", MESH_EXPORT_EXCLUDED, &error));
  g_assert_no_error (error);
  g_assert_cmpint (mesh_file_ignore_state (filter, "world/region/keep.mca"), ==, MESH_EXPORT_EXCLUDED);
  g_assert_true (mesh_file_ignore_set_state (filter, "world/region/keep.mca", MESH_EXPORT_INCLUDED, &error));
  g_assert_no_error (error);
  g_assert_cmpint (mesh_file_ignore_state (filter, "world"), ==, MESH_EXPORT_PARTIAL);
  g_assert_true (mesh_file_ignore_should_expand (filter, "world"));
  g_assert_false (mesh_file_ignore_should_expand (filter, "options.txt"));
  g_assert_false (mesh_file_ignore_path ("world/region/keep.mca", filter));
  g_assert_true (mesh_file_ignore_path ("world/region/other.mca", filter));
  g_assert_true (mesh_file_ignore_path ("world/playerdata/player.dat", filter));
  g_assert_false (mesh_file_ignore_path ("options.txt", filter));

  g_autofree gchar *selection = g_build_filename (root, "export-selection", NULL);
  g_autoptr (MeshFileIgnore) restored = mesh_file_ignore_new (root);
  g_assert_true (mesh_file_ignore_load (restored, selection, &error));
  g_assert_no_error (error);
  g_assert_true (mesh_file_ignore_save (filter, selection, &error));
  g_assert_no_error (error);
  g_assert_true (mesh_file_ignore_load (restored, selection, &error));
  g_assert_no_error (error);
  g_assert_cmpint (mesh_file_ignore_state (restored, "world"), ==, MESH_EXPORT_PARTIAL);
  g_assert_cmpint (mesh_file_ignore_state (restored, "world/region/keep.mca"), ==, MESH_EXPORT_INCLUDED);
  g_assert_cmpint (mesh_file_ignore_state (restored, "world/playerdata/player.dat"), ==, MESH_EXPORT_EXCLUDED);
  g_assert_true (mesh_file_ignore_set_state (restored, "world", MESH_EXPORT_INCLUDED, &error));
  g_assert_no_error (error);
  g_assert_cmpint (mesh_file_ignore_state (restored, "world/region/other.mca"), ==, MESH_EXPORT_INCLUDED);
  g_assert_false (mesh_file_ignore_set_state (restored, "", MESH_EXPORT_EXCLUDED, &error));
  g_assert_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT);
  g_clear_error (&error);
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

static void
assert_export_row (GtkTreeListModel *tree, guint position, const gchar *path, GFileType type)
{
  g_autoptr (GtkTreeListRow) row = gtk_tree_list_model_get_row (tree, position);
  g_assert_nonnull (row);
  g_autoptr (MeshExportFile) file = gtk_tree_list_row_get_item (row);
  g_assert_cmpstr (mesh_export_file_path (file), ==, path);
  g_assert_cmpint (g_file_info_get_file_type (mesh_export_file_info (file)), ==, type);
}

static void
export_selection_tree (void)
{
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-export-tree-XXXXXX", &error);
  g_assert_no_error (error);
  put (root, "config/visible.txt", "included");
  put (root, "config/secret.txt", "ignored");
  put (root, "file2.txt", "longer");
  put (root, "file10.txt", "s");
  put (root, "debug.log", "ignored");
  put (root, "session.lock", "ignored");
  g_autoptr (MeshFileIgnore) filter = mesh_file_ignore_new (root);
  mesh_file_ignore_set_ignored (filter, (const gchar *const[]){ "session.lock", NULL },
                                (const gchar *const[]){ ".log", NULL }, (const gchar *const[]){ "config/secret.txt", NULL });
  g_assert_true (mesh_file_ignore_path ("session.lock", filter));
  g_assert_true (mesh_file_ignore_path ("debug.log", filter));
  g_assert_true (mesh_file_ignore_path ("config/secret.txt", filter));
  g_autoptr (GtkTreeListModel) by_name = mesh_file_ignore_tree_model (filter, FALSE, TRUE);
  g_assert_cmpuint (g_list_model_get_n_items (G_LIST_MODEL (by_name)), ==, 3);
  assert_export_row (by_name, 0, "config", G_FILE_TYPE_DIRECTORY);
  assert_export_row (by_name, 1, "file2.txt", G_FILE_TYPE_REGULAR);
  assert_export_row (by_name, 2, "file10.txt", G_FILE_TYPE_REGULAR);
  g_autoptr (GtkTreeListRow) config = gtk_tree_list_model_get_row (by_name, 0);
  gtk_tree_list_row_set_expanded (config, TRUE);
  g_assert_cmpuint (g_list_model_get_n_items (G_LIST_MODEL (by_name)), ==, 4);
  assert_export_row (by_name, 1, "config/visible.txt", G_FILE_TYPE_REGULAR);
  g_autoptr (GtkTreeListModel) by_size = mesh_file_ignore_tree_model (filter, TRUE, TRUE);
  assert_export_row (by_size, 0, "config", G_FILE_TYPE_DIRECTORY);
  assert_export_row (by_size, 1, "file10.txt", G_FILE_TYPE_REGULAR);
  g_autoptr (GtkTreeListModel) descending = mesh_file_ignore_tree_model (filter, TRUE, FALSE);
  assert_export_row (descending, 1, "file2.txt", G_FILE_TYPE_REGULAR);
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

static void
native_round_trip (void)
{
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-native-pack-XXXXXX", &error);
  g_assert_no_error (error);
  g_autofree gchar *source = g_build_filename (root, "source", NULL);
  g_autofree gchar *destination = g_build_filename (root, "restored", NULL);
  g_autofree gchar *zip = g_build_filename (root, "native.zip", NULL);
  const gchar *profile = "{\"formatVersion\":1,\"components\":["
                         "{\"uid\":\"net.minecraft\",\"version\":\"1.20.1\"},"
                         "{\"uid\":\"net.fabricmc.fabric-loader\",\"version\":\"0.16.0\"}]}";
  put (source, "mmc-pack.json", profile);
  put (source, "instance.cfg", "InstanceType=OneSix\nname=Original\nlastTimePlayed=100\ntotalTimePlayed=1000\n"
                               "OverrideMemory=true\nMaxMemAlloc=3072\niconKey=archived\n");
  put (source, ".minecraft/config/custom.txt", "included");
  put (source, ".minecraft/mods/example.jar", "embedded mod");
  put (source, ".minecraft/saves/Test World/level.dat", "save data");
  put (source, "patches/local.json", "{\"name\":\"local patch\"}");
  put (source, ".minecraft/logs/latest.log", "excluded log");
  put (source, ".minecraft/options.txt", "excluded");
  g_autoptr (MeshFileIgnore) filter = mesh_file_ignore_new (source);
  mesh_file_ignore_set_blocked (filter, (const gchar *const[]){ ".minecraft/options.txt", ".minecraft/logs", NULL });
  g_autoptr (GdkPixbuf) icon = gdk_pixbuf_new (GDK_COLORSPACE_RGB, TRUE, 8, 16, 16);
  gdk_pixbuf_fill (icon, 0xaa3355ff);
  g_autofree gchar *external_icon = g_build_filename (root, "archived.png", NULL);
  g_assert_true (gdk_pixbuf_save (icon, external_icon, "png", &error, NULL));
  g_assert_no_error (error);
  const MeshZipEntry extra = { .name = "archived.png", .source = external_icon };
  g_assert_true (mesh_instance_export_write (zip, source, "Wrapped Instance", mesh_file_ignore_path, filter, &extra, &error));
  g_assert_no_error (error);
  g_autoptr (GPtrArray) entries = mesh_zip_list_entries (zip, &error);
  g_assert_no_error (error);
  g_assert_true (g_ptr_array_find_with_equal_func (entries, "Wrapped Instance/instance.cfg", g_str_equal, NULL));
  g_assert_true (g_ptr_array_find_with_equal_func (entries, "Wrapped Instance/mmc-pack.json", g_str_equal, NULL));
  g_assert_true (g_ptr_array_find_with_equal_func (entries, "Wrapped Instance/archived.png", g_str_equal, NULL));
  mesh_file_ignore_set_blocked (filter, (const gchar *const[]){ "instance.cfg", NULL });
  g_assert_false (mesh_instance_export_write (zip, source, "Wrapped Instance", mesh_file_ignore_path, filter, &extra, &error));
  g_assert_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA);
  g_clear_error (&error);
  mesh_file_ignore_set_blocked (filter, (const gchar *const[]){ "mmc-pack.json", NULL });
  g_assert_false (mesh_instance_export_write (zip, source, "Wrapped Instance", mesh_file_ignore_path, filter, &extra, &error));
  g_assert_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA);
  g_clear_error (&error);
  g_autofree gchar *source_icon = g_build_filename (source, "archived.png", NULL);
  g_assert_false (g_file_test (source_icon, G_FILE_TEST_EXISTS));
  run_import (zip, destination, FALSE, &error);
  g_assert_no_error (error);
  assert_contents (destination, "mmc-pack.json", profile);
  assert_contents (destination, ".minecraft/config/custom.txt", "included");
  assert_contents (destination, ".minecraft/mods/example.jar", "embedded mod");
  assert_contents (destination, ".minecraft/saves/Test World/level.dat", "save data");
  assert_contents (destination, "patches/local.json", "{\"name\":\"local patch\"}");
  g_autofree gchar *logs = g_build_filename (destination, ".minecraft", "logs", NULL);
  g_assert_false (g_file_test (logs, G_FILE_TEST_EXISTS));
  g_autofree gchar *options = g_build_filename (destination, ".minecraft", "options.txt", NULL);
  g_assert_false (g_file_test (options, G_FILE_TEST_EXISTS));
  g_autofree gchar *cfg = g_build_filename (destination, "instance.cfg", NULL);
  g_autoptr (GHashTable) entry = mesh_ini_read (cfg, &error);
  g_assert_no_error (error);
  g_assert_cmpstr (g_hash_table_lookup (entry, "name"), ==, "Fixture");
  g_assert_cmpstr (g_hash_table_lookup (entry, "InstanceType"), ==, "OneSix");
  g_assert_cmpstr (g_hash_table_lookup (entry, "OverrideMemory"), ==, "true");
  g_assert_cmpstr (g_hash_table_lookup (entry, "MaxMemAlloc"), ==, "3072");
  g_assert_cmpstr (g_hash_table_lookup (entry, "iconKey"), ==, "archived");
  g_assert_false (g_hash_table_contains (entry, "totalTimePlayed"));
  g_autofree gchar *global = g_build_filename (root, "global-icons", NULL);
  g_autoptr (MeshIconList) icons = mesh_icon_list_new (NULL, global, NULL, NULL, NULL, &error);
  g_assert_no_error (error);
  g_autoptr (GdkPaintable) displayed = mesh_icon_list_lookup_local (icons, "archived", destination, 48, 1);
  g_assert_true (MESH_IS_FILE_ICON (displayed));
  g_autoptr (GdkPixbuf) displayed_pixels = mesh_file_icon_pixels (MESH_FILE_ICON (displayed), 48, 48);
  g_assert_nonnull (displayed_pixels);
  const guint8 *pixel = gdk_pixbuf_read_pixels (displayed_pixels);
  g_assert_cmpuint (pixel[0], ==, 0xaa);
  g_assert_cmpuint (pixel[1], ==, 0x33);
  g_assert_false (mesh_icon_list_has_file (icons, "archived"));
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

static void
provider_round_trip (void)
{
  static const gchar index[] =
      "{\"formatVersion\":1,\"game\":\"minecraft\",\"name\":\"Demo Pack\",\"versionId\":\"2.1\","
      "\"dependencies\":{\"minecraft\":\"1.21\",\"fabric-loader\":\"0.16.0\"},\"files\":[]}";
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-pack-roundtrip-XXXXXX", &error);
  g_assert_no_error (error);
  g_autofree gchar *archives = g_build_filename (root, "pack.mrpack", NULL);
  g_autofree gchar *untrusted = g_build_filename (root, "untrusted", NULL);
  g_autofree gchar *trusted = g_build_filename (root, "trusted", NULL);
  g_autoptr (GBytes) metadata = g_bytes_new_static (index, sizeof index - 1);
  g_autoptr (GBytes) base = g_bytes_new_static ("base", 4);
  g_autoptr (GBytes) client = g_bytes_new_static ("client", 6);
  const MeshZipEntry entries[] = {
    { .name = "wrapper/modrinth.index.json", .contents = metadata },
    { .name = "wrapper/overrides/config/example.txt", .contents = base },
    { .name = "wrapper/client-overrides/config/example.txt", .contents = client },
    { .name = "wrapper/server-overrides/no-server.txt", .contents = base },
    { .name = "wrapper/overrides/mods/extra.jar", .contents = base },
    { .name = "wrapper/overrides/resourcepacks/textures.zip", .contents = base },
    { .name = "wrapper/client-overrides/shaderpacks/shader.zip", .contents = client },
  };
  g_assert_true (mesh_zip_write (archives, entries, G_N_ELEMENTS (entries), NULL, NULL, NULL, &error));
  g_assert_no_error (error);
  run_import (archives, untrusted, FALSE, &error);
  g_assert_error (error, G_IO_ERROR, G_IO_ERROR_PERMISSION_DENIED);
  g_clear_error (&error);
  run_import (archives, trusted, TRUE, &error);
  g_assert_no_error (error);
  g_autofree gchar *ini_path = g_build_filename (trusted, "instance.cfg", NULL);
  g_autoptr (GHashTable) ini = mesh_ini_read (ini_path, &error);
  g_assert_no_error (error);
  g_assert_cmpstr (g_hash_table_lookup (ini, "name"), ==, "Fixture");
  g_assert_cmpstr (g_hash_table_lookup (ini, "PackProvider"), ==, "modrinth");
  g_assert_cmpstr (g_hash_table_lookup (ini, "PackVersionLabel"), ==, "2.1");
  g_autofree gchar *source = g_build_filename (trusted, ".minecraft", NULL);
  g_autofree gchar *config = g_build_filename (source, "config", "example.txt", NULL);
  g_autofree gchar *contents = NULL;
  g_assert_true (g_file_get_contents (config, &contents, NULL, &error));
  g_assert_no_error (error);
  g_assert_cmpstr (contents, ==, "client");
  g_autoptr (GPtrArray) paths = mesh_pack_contents_read (trusted, &error);
  g_assert_no_error (error);
  assert_paths (paths, (const gchar *const[]){ "config/example.txt", "mods/extra.jar",
                                               "resourcepacks/textures.zip", "shaderpacks/shader.zip", NULL });

  const gchar *const manifest[] = { "modrinth.index.json", "manifest.json" };
  for (guint i = 0; i < G_N_ELEMENTS (manifest); ++i)
    {
      g_autofree gchar *file = g_strdup_printf ("export-%u.%s", i, i == 0 ? "mrpack" : "zip");
      g_autofree gchar *export = g_build_filename (root, file, NULL);
      const MeshPackExportOptions options = { .instance_root = trusted, .game_root = source, .output = export, .name = "Export", .version = "1", .offline = TRUE, .exclude = exclude_mods };
      g_autoptr (MeshTask) task = i == 0 ? mesh_modrinth_pack_export_new (&options) : mesh_flame_pack_export_new (&options);
      g_autoptr (GMainLoop) loop = g_main_loop_new (NULL, FALSE);
      g_signal_connect (task, "finished", G_CALLBACK (export_finished), loop);
      g_assert_true (mesh_task_start (task));
      g_main_loop_run (loop);
      const GError *problem = mesh_task_error (task);
      g_assert_no_error (problem);
      g_assert_cmpint (mesh_task_state (task), ==, MESH_TASK_SUCCEEDED);
      g_autoptr (GPtrArray) zipped = mesh_zip_list_entries (export, &error);
      g_assert_no_error (error);
      g_assert_true (g_ptr_array_find_with_equal_func (zipped, manifest[i], g_str_equal, NULL));
      g_assert_true (g_ptr_array_find_with_equal_func (zipped, "overrides/config/example.txt", g_str_equal, NULL));
      g_autofree gchar *name = g_strdup_printf ("import-%u", i);
      g_autofree gchar *destination = g_build_filename (root, name, NULL);
      run_import (export, destination, FALSE, &error);
      g_assert_no_error (error);
      g_autoptr (GPtrArray) restored = mesh_pack_contents_read (destination, &error);
      g_assert_no_error (error);
      assert_paths (restored, (const gchar *const[]){ "config/example.txt", "resourcepacks/textures.zip", "shaderpacks/shader.zip", NULL });
      assert_contents (destination, ".minecraft/config/example.txt", "client");
      assert_contents (destination, ".minecraft/resourcepacks/textures.zip", "base");
      assert_contents (destination, ".minecraft/shaderpacks/shader.zip", "client");
      g_autoptr (GHashTable) versions = mesh_pack_export_components (destination, &error);
      g_assert_no_error (error);
      g_assert_cmpstr (g_hash_table_lookup (versions, "net.minecraft"), ==, "1.21");
      g_assert_cmpstr (g_hash_table_lookup (versions, "net.fabricmc.fabric-loader"), ==, "0.16.0");
      g_assert_cmpuint (g_hash_table_size (versions), ==, 2);
    }
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

static JsonNode *
read_index (const gchar *archive, const gchar *name)
{
  g_autoptr (GError) error = NULL;
  g_autoptr (GBytes) bytes = mesh_zip_read_file (archive, name, 1024 * 1024, NULL, &error);
  g_assert_no_error (error);
  g_assert_nonnull (bytes);
  gsize size = 0;
  const gchar *data = g_bytes_get_data (bytes, &size);
  g_assert_true (g_utf8_validate (data, size, NULL));
  JsonNode *index = mesh_json_parse (bytes, TRUE, &error);
  g_assert_no_error (error);
  g_assert_true (JSON_NODE_HOLDS_OBJECT (index));
  return index;
}

static void
run_export (const MeshPackExportOptions *options, gboolean modrinth, GIOErrorEnum expected_error)
{
  g_autoptr (MeshTask) task = modrinth ? mesh_modrinth_pack_export_new (options) : mesh_flame_pack_export_new (options);
  g_autoptr (GMainLoop) loop = g_main_loop_new (NULL, FALSE);
  g_signal_connect (task, "finished", G_CALLBACK (export_finished), loop);
  g_assert_true (mesh_task_start (task));
  g_main_loop_run (loop);
  const GError *error = mesh_task_error (task);
  if (expected_error)
    {
      g_assert_error (error, G_IO_ERROR, (gint) expected_error);
      g_assert_cmpint (mesh_task_state (task), ==, MESH_TASK_FAILED);
    }
  else
    {
      g_assert_no_error (error);
      g_assert_cmpint (mesh_task_state (task), ==, MESH_TASK_SUCCEEDED);
    }
}

static void
provider_loader_formats (void)
{
  const struct
  {
    const gchar *game, *component, *version, *modrinth_key, *curseforge_id;
    gboolean fabric_compatibility;
  } cases[] = {
    { "1.21.1", NULL, NULL, NULL, NULL, FALSE },
    { "1.20.1", "net.minecraftforge", "47.3.0", "forge", "forge-47.3.0", FALSE },
    { "1.20.1", "net.neoforged", "47.1.106", "neoforge", "neoforge-1.20.1-47.1.106", FALSE },
    { "1.21.1", "net.neoforged", "21.1.1", "neoforge", "neoforge-21.1.1", FALSE },
    { "1.21.1", "net.fabricmc.fabric-loader", "0.16.0", "fabric-loader", "fabric-0.16.0", FALSE },
    { "1.20.1", "org.quiltmc.quilt-loader", "0.26.0", "quilt-loader", "quilt-0.26.0", TRUE },
  };
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-export-loaders-XXXXXX", &error);
  g_assert_no_error (error);
  g_autofree gchar *game = g_build_filename (root, ".minecraft", NULL);
  put (game, "config/ayarlar.txt", "değer=ş");
  for (guint i = 0; i < G_N_ELEMENTS (cases); ++i)
    {
      g_autofree gchar *loader = cases[i].component ? g_strdup_printf (",{"
                                                                       "\"uid\":\"%s\",\"version\":\"%s\"}",
                                                                       cases[i].component, cases[i].version)
                                                    : g_strdup ("");
      g_autofree gchar *profile = g_strdup_printf ("{\"formatVersion\":1,\"components\":[{\"uid\":\"net.minecraft\","
                                                   "\"version\":\"%s\"}%s%s]}",
                                                   cases[i].game, loader, cases[i].fabric_compatibility ? ",{\"uid\":\"net.fabricmc.fabric-loader\",\"version\":\"0.16.0\"}" : "");
      put (root, "mmc-pack.json", profile);
      for (guint j = 0; j < 2; ++j)
        {
          const gboolean modrinth = j == 0;
          const gchar *manifest = modrinth ? "modrinth.index.json" : "manifest.json";
          g_autofree gchar *archive = g_strdup_printf ("%s/pack-%u.%s", root, i, modrinth ? "mrpack" : "zip");
          const MeshPackExportOptions options = {
            .instance_root = root,
            .game_root = game,
            .output = archive,
            .offline = TRUE,
            .name = "Türkçe Paket",
            .version = "2.1.0",
            .description = "Açıklama",
            .author = "Yazar",
            .recommended_memory = 4096,
          };
          run_export (&options, modrinth, 0);
          g_autoptr (JsonNode) node = read_index (archive, manifest);
          JsonObject *index = json_node_get_object (node);
          g_assert_cmpstr (json_object_get_string_member (index, "name"), ==, options.name);
          g_assert_cmpuint (json_array_get_length (json_object_get_array_member (index, "files")), ==, 0);
          if (modrinth)
            {
              g_assert_cmpint (json_object_get_int_member (index, "formatVersion"), ==, 1);
              g_assert_cmpstr (json_object_get_string_member (index, "game"), ==, "minecraft");
              g_assert_cmpstr (json_object_get_string_member (index, "summary"), ==, options.description);
              g_assert_cmpstr (json_object_get_string_member (index, "versionId"), ==, options.version);
              JsonObject *dependencies = json_object_get_object_member (index, "dependencies");
              g_assert_cmpuint (json_object_get_size (dependencies), ==, cases[i].component ? 2 : 1);
              g_assert_cmpstr (json_object_get_string_member (dependencies, "minecraft"), ==, cases[i].game);
              if (cases[i].component)
                g_assert_cmpstr (json_object_get_string_member (dependencies, cases[i].modrinth_key), ==, cases[i].version);
            }
          else
            {
              g_assert_cmpint (json_object_get_int_member (index, "manifestVersion"), ==, 1);
              g_assert_cmpstr (json_object_get_string_member (index, "manifestType"), ==, "minecraftModpack");
              g_assert_cmpstr (json_object_get_string_member (index, "overrides"), ==, "overrides");
              g_assert_cmpstr (json_object_get_string_member (index, "version"), ==, options.version);
              g_assert_cmpstr (json_object_get_string_member (index, "author"), ==, options.author);
              JsonObject *minecraft = json_object_get_object_member (index, "minecraft");
              g_assert_cmpstr (json_object_get_string_member (minecraft, "version"), ==, cases[i].game);
              g_assert_cmpint (json_object_get_int_member (minecraft, "recommendedRam"), ==, 4096);
              JsonArray *loaders = json_object_get_array_member (minecraft, "modLoaders");
              g_assert_cmpuint (json_array_get_length (loaders), ==, cases[i].component ? 1 : 0);
              if (cases[i].component)
                {
                  JsonObject *object = json_array_get_object_element (loaders, 0);
                  g_assert_cmpstr (json_object_get_string_member (object, "id"), ==, cases[i].curseforge_id);
                  g_assert_true (json_object_get_boolean_member (object, "primary"));
                }
            }
          g_autofree gchar *target = g_strdup_printf ("%s/restored-%u-%u", root, i, j);
          run_import (archive, target, FALSE, &error);
          g_assert_no_error (error);
          assert_contents (target, ".minecraft/config/ayarlar.txt", "değer=ş");
          g_autoptr (GHashTable) installed = mesh_pack_export_components (target, &error);
          g_assert_no_error (error);
          g_assert_cmpstr (g_hash_table_lookup (installed, "net.minecraft"), ==, cases[i].game);
          g_assert_cmpuint (g_hash_table_size (installed), ==, cases[i].component ? 2 : 1);
          if (cases[i].component)
            g_assert_cmpstr (g_hash_table_lookup (installed, cases[i].component), ==, cases[i].version);
        }
    }
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

static JsonObject *
find_modrinth_file (JsonArray *files, const gchar *path)
{
  for (guint i = 0; i < json_array_get_length (files); ++i)
    {
      JsonObject *record = json_array_get_object_element (files, i);
      if (g_str_equal (json_object_get_string_member (record, "path"), path))
        return record;
    }
  return NULL;
}

static void
provider_content_formats (void)
{
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-export-content-XXXXXX", &error);
  g_assert_no_error (error);
  g_autofree gchar *game = g_build_filename (root, ".minecraft", NULL);
  put (root, "mmc-pack.json", "{\"formatVersion\":1,\"components\":[{\"uid\":\"net.minecraft\",\"version\":\"1.21.1\"}]}");
  put (game, "config/shared.toml", "shared");
  put (game, "logs/latest.log", "private");
  put (game, "mods/local.jar", "local");
  const struct
  {
    const gchar *folder, *file, *body, *indexed_body, *project, *version, *url;
  } assets[] = {
    { "mods", "library.jar", "binary one", "binary one", "123", "456", "https://cdn.modrinth.com/data/project/versions/version/library.jar" },
    { "mods", "addon.jar.disabled", "binary two", "binary two", "124", "457", "https://github.com/example/addon/releases/download/v1/addon.jar" },
    { "mods", "stale.jar", "new bytes", "old bytes", "125", "458", "https://cdn.modrinth.com/stale.jar" },
    { "resourcepacks", "textures.zip", "textures", "textures", "126", "459", "https://gitlab.com/example/files/textures.zip" },
    { "mods", "outside.jar", "outside", "outside", NULL, NULL, "https://example.org/outside.jar" },
    { "mods", "space.jar", "space", "space", NULL, NULL, "https://github.com/example/has space.jar" },
  };
  g_autoptr (MeshFileIgnore) filter = mesh_file_ignore_new (game);
  mesh_file_ignore_set_ignored (filter, NULL, NULL, (const gchar *const[]){
                                                        "logs",
                                                        "mods/.index",
                                                        "resourcepacks/.index",
                                                        NULL,
                                                    });
  for (guint j = 0; j < 2; ++j)
    {
      gboolean modrinth = j == 0;
      for (guint i = 0; i < G_N_ELEMENTS (assets); ++i)
        {
          g_autofree gchar *directory = g_build_filename (game, assets[i].folder, NULL);
          put (directory, assets[i].file, assets[i].body);
          g_autoptr (MeshModMetadataIndex) index = mesh_mod_metadata_index_new (directory);
          g_assert_true (mesh_mod_metadata_index_load (index, &error));
          g_autofree gchar *sha1 = g_compute_checksum_for_string (G_CHECKSUM_SHA1, assets[i].indexed_body, -1);
          const MeshModOrigin origin = {
            .filename = (gchar *) assets[i].file,
            .sha1 = sha1,
            .platform = modrinth ? "modrinth" : "curseforge",
            .project_id = (gchar *) assets[i].project,
            .version_id = (gchar *) assets[i].version,
            .download_url = (gchar *) assets[i].url,
          };
          g_assert_true (mesh_mod_metadata_index_put (index, &origin, &error));
          g_assert_no_error (error);
        }
      if (!modrinth)
        {
          g_autofree gchar *mods = g_build_filename (game, "mods", NULL);
          put (mods, "duplicate-library.jar.disabled", assets[0].body);
          g_autoptr (MeshModMetadataIndex) index = mesh_mod_metadata_index_new (mods);
          g_assert_true (mesh_mod_metadata_index_load (index, &error));
          g_autofree gchar *sha1 = g_compute_checksum_for_string (G_CHECKSUM_SHA1, assets[0].body, -1);
          const MeshModOrigin origin = {
            .filename = "duplicate-library.jar.disabled",
            .platform = "curseforge",
            .project_id = "123",
            .version_id = "456",
            .sha1 = sha1,
          };
          g_assert_true (mesh_mod_metadata_index_put (index, &origin, &error));
          g_assert_no_error (error);
        }
      for (guint optional = 0; optional <= 1; ++optional)
        {
          g_autofree gchar *archive = g_strdup_printf ("%s/content-%u.%s", root, optional, modrinth ? "mrpack" : "zip");
          MeshPackExportOptions options = {
            .instance_root = root,
            .game_root = game,
            .output = archive,
            .offline = TRUE,
            .name = "Contents",
            .version = "1.0.0",
            .disabled_optional = optional,
            .exclude = mesh_file_ignore_path,
            .filter_data = filter,
          };
          run_export (&options, modrinth, 0);
          g_autoptr (GPtrArray) entries = mesh_zip_list_entries (archive, &error);
          g_assert_no_error (error);
          const gchar *manifest = modrinth ? "modrinth.index.json" : "manifest.json";
          g_autoptr (JsonNode) node = read_index (archive, manifest);
          g_assert_true (g_ptr_array_find_with_equal_func (entries, "overrides/mods/stale.jar", g_str_equal, NULL));
          g_assert_true (g_ptr_array_find_with_equal_func (entries, "overrides/mods/local.jar", g_str_equal, NULL));
          g_assert_true (g_ptr_array_find_with_equal_func (entries, "overrides/mods/outside.jar", g_str_equal, NULL));
          g_assert_true (g_ptr_array_find_with_equal_func (entries, "overrides/mods/space.jar", g_str_equal, NULL));
          g_assert_true (g_ptr_array_find_with_equal_func (entries, "overrides/config/shared.toml", g_str_equal, NULL));
          for (guint i = 0; i < entries->len; ++i)
            {
              const gchar *name = entries->pdata[i];
              g_assert_null (strstr (name, "/.index/"));
              g_assert_null (strstr (name, "/logs/"));
              g_assert_cmpstr (name, !=, "overrides/mods/library.jar");
              g_assert_cmpstr (name, !=, "overrides/resourcepacks/textures.zip");
            }
          JsonArray *files = json_object_get_array_member (json_node_get_object (node), "files");
          g_assert_cmpuint (json_array_get_length (files), ==, modrinth && !optional ? 2 : 3);
          if (modrinth)
            {
              const guint indices[] = { 0, 1, 3 };
              for (guint i = 0; i < G_N_ELEMENTS (indices); ++i)
                {
                  guint item = indices[i];
                  g_autofree gchar *relative = g_strconcat (assets[item].folder, "/", assets[item].file, NULL);
                  g_autofree gchar *path = mesh_pack_contents_canonical (relative);
                  JsonObject *file = find_modrinth_file (files, path);
                  if (item == 1 && !optional)
                    {
                      g_assert_null (file);
                      g_assert_true (g_ptr_array_find_with_equal_func (entries, "overrides/mods/addon.jar.disabled", g_str_equal, NULL));
                      continue;
                    }
                  g_assert_nonnull (file);
                  g_autofree gchar *sha1 = g_compute_checksum_for_string (G_CHECKSUM_SHA1, assets[item].body, -1);
                  g_autofree gchar *sha512 = g_compute_checksum_for_string (G_CHECKSUM_SHA512, assets[item].body, -1);
                  JsonObject *hashes = json_object_get_object_member (file, "hashes");
                  g_assert_cmpstr (json_object_get_string_member (hashes, "sha1"), ==, sha1);
                  g_assert_cmpstr (json_object_get_string_member (hashes, "sha512"), ==, sha512);
                  g_assert_cmpint (json_object_get_int_member (file, "fileSize"), ==, strlen (assets[item].body));
                  JsonArray *urls = json_object_get_array_member (file, "downloads");
                  g_assert_cmpuint (json_array_get_length (urls), ==, 1);
                  g_assert_cmpstr (json_array_get_string_element (urls, 0), ==, assets[item].url);
                  if (item == 1)
                    {
                      JsonObject *env = json_object_get_object_member (file, "env");
                      g_assert_cmpstr (json_object_get_string_member (env, "client"), ==, "optional");
                      g_assert_cmpstr (json_object_get_string_member (env, "server"), ==, "optional");
                      g_assert_false (g_ptr_array_find_with_equal_func (entries, "overrides/mods/addon.jar.disabled", g_str_equal, NULL));
                    }
                }
            }
          else
            {
              const gint ids[] = { 123, 124, 126 };
              for (guint i = 0; i < json_array_get_length (files); ++i)
                {
                  JsonObject *file = json_array_get_object_element (files, i);
                  gint64 id = json_object_get_int_member (file, "projectID");
                  g_assert_true (id == ids[0] || id == ids[1] || id == ids[2]);
                  g_assert_cmpint (json_object_get_int_member (file, "fileID"), ==, id + 333);
                  g_assert_cmpint (json_object_get_boolean_member (file, "required"), ==, !(optional && id == 124));
                }
              g_autoptr (GBytes) list = mesh_zip_read_file (archive, "modlist.html", 65536, NULL, &error);
              g_assert_no_error (error);
              gsize size = 0;
              const gchar *html = g_bytes_get_data (list, &size);
              g_assert_nonnull (g_strstr_len (html, size, "curseforge.com"));
              g_assert_nonnull (g_strstr_len (html, size, "library.jar"));
            }
        }
    }
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

static void
modrinth_duplicate_target (void)
{
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-mrpack-target-XXXXXX", &error);
  g_assert_no_error (error);
  g_autofree gchar *game = g_build_filename (root, ".minecraft", NULL);
  g_autofree gchar *mods = g_build_filename (game, "mods", NULL);
  g_autofree gchar *archive = g_build_filename (root, "pack.mrpack", NULL);
  put (root, "mmc-pack.json", "{\"formatVersion\":1,\"components\":[{\"uid\":\"net.minecraft\",\"version\":\"1.21.1\"}]}");
  put (mods, "shared.jar", "enabled");
  put (mods, "shared.jar.disabled", "disabled");
  g_autoptr (MeshModMetadataIndex) metadata = mesh_mod_metadata_index_new (mods);
  g_autofree gchar *disabled_hash = g_compute_checksum_for_string (G_CHECKSUM_SHA1, "disabled", -1);
  const MeshModOrigin inactive = {
    .filename = "shared.jar.disabled",
    .platform = "modrinth",
    .project_id = "disabled",
    .version_id = "disabled",
    .sha1 = disabled_hash,
    .download_url = "https://cdn.modrinth.com/disabled.jar",
  };
  g_assert_true (mesh_mod_metadata_index_put (metadata, &inactive, &error));
  g_assert_no_error (error);
  g_autoptr (MeshFileIgnore) filter = mesh_file_ignore_new (game);
  mesh_file_ignore_set_blocked (filter, (const gchar *const[]){ "mods/.index", NULL });
  const MeshPackExportOptions options = {
    .instance_root = root,
    .game_root = game,
    .output = archive,
    .offline = TRUE,
    .name = "Same name",
    .version = "1",
    .disabled_optional = TRUE,
    .exclude = mesh_file_ignore_path,
    .filter_data = filter,
  };
  run_export (&options, TRUE, 0);
  g_autoptr (JsonNode) node = read_index (archive, "modrinth.index.json");
  JsonArray *files = json_object_get_array_member (json_node_get_object (node), "files");
  g_assert_cmpuint (json_array_get_length (files), ==, 0);
  g_autoptr (GBytes) enabled = mesh_zip_read_file (archive, "overrides/mods/shared.jar", 1024, NULL, &error);
  g_assert_no_error (error);
  g_assert_cmpmem (g_bytes_get_data (enabled, NULL), g_bytes_get_size (enabled), "enabled", 7);
  g_autoptr (GBytes) disabled = mesh_zip_read_file (archive, "overrides/mods/shared.jar.disabled", 1024, NULL, &error);
  g_assert_no_error (error);
  g_assert_cmpmem (g_bytes_get_data (disabled, NULL), g_bytes_get_size (disabled), "disabled", 8);
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

static void
invalid_export_preserves_destination (void)
{
  const struct
  {
    const gchar *components, *name, *version;
    GIOErrorEnum error;
  } cases[] = {
    { "[]", "Pack", "1", G_IO_ERROR_INVALID_DATA },
    { "[{\"uid\":\"net.minecraft\",\"version\":\"1.20.1\"},{\"uid\":\"net.minecraftforge\",\"version\":\"47.3.0\"},"
      "{\"uid\":\"net.fabricmc.fabric-loader\",\"version\":\"0.16.0\"}]",
      "Pack", "1", G_IO_ERROR_INVALID_DATA },
    { "[{\"uid\":\"net.minecraft\",\"version\":\"1.20.1\"}]", "  ", "1", G_IO_ERROR_INVALID_ARGUMENT },
    { "[{\"uid\":\"net.minecraft\",\"version\":\"1.20.1\"}]", "Pack", "", G_IO_ERROR_INVALID_ARGUMENT },
  };
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-rejected-exports-XXXXXX", &error);
  g_assert_no_error (error);
  g_autofree gchar *game = g_build_filename (root, ".minecraft", NULL);
  put (game, "config/file.txt", "selected");
  for (guint mode = 0; mode < 2; ++mode)
    {
      gboolean modrinth = mode == 0;
      const gchar *file = modrinth ? "existing.mrpack" : "existing.zip";
      g_autofree gchar *archive = g_build_filename (root, file, NULL);
      put (root, file, "previous file");
      for (guint i = 0; i < G_N_ELEMENTS (cases); ++i)
        {
          g_autofree gchar *profile = g_strdup_printf ("{\"formatVersion\":1,\"components\":%s}", cases[i].components);
          put (root, "mmc-pack.json", profile);
          const MeshPackExportOptions options = {
            .instance_root = root,
            .game_root = game,
            .output = archive,
            .offline = TRUE,
            .name = cases[i].name,
            .version = cases[i].version,
          };
          run_export (&options, modrinth, cases[i].error);
          assert_contents (root, file, "previous file");
        }
    }
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

static void
cancel_export_on_start (MeshTask *task, gpointer data)
{
  (void) data;
  g_assert_true (mesh_task_abort (task));
}

static void
cancelled_export_preserves_destination (void)
{
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-export-cancelled-XXXXXX", &error);
  g_assert_no_error (error);
  g_autofree gchar *game = g_build_filename (root, ".minecraft", NULL);
  put (root, "mmc-pack.json", "{\"formatVersion\":1,\"components\":[{\"uid\":\"net.minecraft\",\"version\":\"1.20.1\"}]}");
  put (game, "config/settings.txt", "selected");
  for (guint i = 0; i < 2; ++i)
    {
      const gchar *name = i ? "existing.zip" : "existing.mrpack";
      g_autofree gchar *archive = g_build_filename (root, name, NULL);
      put (root, name, "previous file");
      const MeshPackExportOptions options = {
        .instance_root = root,
        .game_root = game,
        .output = archive,
        .offline = TRUE,
        .name = "Cancelled",
        .version = "1",
      };
      g_autoptr (MeshTask) task = i ? mesh_flame_pack_export_new (&options) : mesh_modrinth_pack_export_new (&options);
      g_autoptr (GMainLoop) loop = g_main_loop_new (NULL, FALSE);
      g_signal_connect (task, "started", G_CALLBACK (cancel_export_on_start), NULL);
      g_signal_connect (task, "finished", G_CALLBACK (export_finished), loop);
      g_assert_true (mesh_task_start (task));
      g_main_loop_run (loop);
      g_assert_cmpint (mesh_task_state (task), ==, MESH_TASK_ABORTED);
      assert_contents (root, name, "previous file");
    }
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

static void
provider_extensions (void)
{
  const gchar *const cases[][3] = {
    { "pack", "pack.mrpack", "pack.zip" },
    { "pack.zip", "pack.mrpack", "pack.zip" },
    { "pack.mrpack", "pack.mrpack", "pack.zip" },
    { "pack.ZIP", "pack.mrpack", "pack.zip" },
    { "pack.mrpack.backup", "pack.mrpack.backup.mrpack", "pack.mrpack.backup.zip" },
  };
  for (guint i = 0; i < G_N_ELEMENTS (cases); ++i)
    {
      g_autofree gchar *name = mesh_pack_export_filename (cases[i][0], TRUE);
      g_autofree gchar *zip = mesh_pack_export_filename (cases[i][0], FALSE);
      g_assert_cmpstr (name, ==, cases[i][1]);
      g_assert_cmpstr (zip, ==, cases[i][2]);
    }
}

static void
respond_to_embedded_mod (const MeshPackPrompt *prompt, GTask *reply, gpointer data)
{
  gboolean *allow = data;
  g_assert_true (g_main_context_is_owner (g_main_context_default ()));
  g_assert_nonnull (prompt->untrusted);
  g_assert_cmpstr (prompt->untrusted[0], ==, "mods/embedded.jar");
  g_assert_null (prompt->untrusted[1]);
  g_assert_cmpuint (prompt->blocked_count, ==, 0);
  g_task_return_boolean (reply, *allow);
}

static void
provider_trust_prompt (void)
{
  const gchar *const names[] = { "modrinth.index.json", "manifest.json" };
  const gchar *const manifests[] = {
    "{\"formatVersion\":1,\"game\":\"minecraft\",\"name\":\"Embedded\",\"versionId\":\"1\","
    "\"dependencies\":{\"minecraft\":\"1.20.1\"},\"files\":[]}",
    "{\"manifestType\":\"minecraftModpack\",\"manifestVersion\":1,\"name\":\"Embedded\","
    "\"minecraft\":{\"version\":\"1.20.1\",\"modLoaders\":[]},\"files\":[]}",
  };
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-pack-trust-XXXXXX", &error);
  g_assert_no_error (error);
  for (guint i = 0; i < G_N_ELEMENTS (names); ++i)
    {
      g_autofree gchar *archive = g_strdup_printf ("%s/pack-%u.zip", root, i);
      g_autofree gchar *declined = g_strdup_printf ("%s/declined-%u", root, i);
      g_autofree gchar *approved = g_strdup_printf ("%s/approved-%u", root, i);
      g_autoptr (GBytes) metadata = g_bytes_new_static (manifests[i], strlen (manifests[i]));
      g_autoptr (GBytes) fixture = g_bytes_new_static ("fixture", 7);
      const MeshZipEntry entries[] = {
        { .name = names[i], .contents = metadata },
        { .name = "overrides/mods/embedded.jar", .contents = fixture },
      };
      g_assert_true (mesh_zip_write (archive, entries, G_N_ELEMENTS (entries), NULL, NULL, NULL, &error));
      g_assert_no_error (error);
      gboolean allow = FALSE;
      run_import_with_prompt (archive, declined, TRUE, respond_to_embedded_mod, &allow, &error);
      g_assert_error (error, G_IO_ERROR, G_IO_ERROR_CANCELLED);
      g_clear_error (&error);
      allow = TRUE;
      run_import_with_prompt (archive, approved, FALSE, respond_to_embedded_mod, &allow, &error);
      g_assert_no_error (error);
      assert_contents (approved, ".minecraft/mods/embedded.jar", "fixture");
    }
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

static void
provider_archive_root (void)
{
  const gchar *const manifests[] = {
    "{\"formatVersion\":1,\"game\":\"minecraft\",\"name\":\"Root\",\"versionId\":\"1\","
    "\"dependencies\":{\"minecraft\":\"1.21.1\"},\"files\":[]}",
    "{\"manifestType\":\"minecraftModpack\",\"manifestVersion\":1,\"name\":\"Root\","
    "\"minecraft\":{\"version\":\"1.21.1\",\"modLoaders\":[]},\"files\":[]}",
  };
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-import-root-XXXXXX", &error);
  g_assert_no_error (error);
  for (guint provider = 0; provider < G_N_ELEMENTS (manifests); ++provider)
    for (guint wrapped = 0; wrapped < 2; ++wrapped)
      {
        const gchar *prefix = wrapped ? "Wrapped pack/" : "";
        g_autofree gchar *archive = g_strdup_printf ("%s/pack-%u-%u.zip", root, provider, wrapped);
        g_autofree gchar *destination = g_strdup_printf ("%s/instance-%u-%u", root, provider, wrapped);
        g_autofree gchar *manifest = g_strconcat (prefix, provider ? "manifest.json" : "modrinth.index.json", NULL);
        g_autofree gchar *config = g_strconcat (prefix, "overrides/instance.cfg", NULL);
        g_autofree gchar *content = g_strconcat (prefix, "overrides/config/common.txt", NULL);
        g_autofree gchar *technic = g_strconcat (prefix, "bin/version.json", NULL);
        g_autoptr (GBytes) metadata = g_bytes_new_static (manifests[provider], strlen (manifests[provider]));
        g_autoptr (GBytes) fixture = g_bytes_new_static ("fixture", 7);
        const MeshZipEntry entries[] = {
          { .name = config, .contents = fixture },
          { .name = technic, .contents = fixture },
          { .name = manifest, .contents = metadata },
          { .name = content, .contents = fixture },
        };
        g_assert_true (mesh_zip_write (archive, entries, G_N_ELEMENTS (entries), NULL, NULL, NULL, &error));
        g_assert_no_error (error);
        g_autofree gchar *uri = g_filename_to_uri (archive, NULL, &error);
        g_assert_no_error (error);
        run_import (uri, destination, TRUE, &error);
        g_assert_no_error (error);
        assert_contents (destination, ".minecraft/instance.cfg", "fixture");
        assert_contents (destination, ".minecraft/config/common.txt", "fixture");
        g_autofree gchar *cfg_path = g_build_filename (destination, "instance.cfg", NULL);
        g_autoptr (GHashTable) ini = mesh_ini_read (cfg_path, &error);
        g_assert_no_error (error);
        g_assert_cmpstr (g_hash_table_lookup (ini, "PackProvider"), ==, provider ? "curseforge" : "modrinth");
        g_assert_cmpstr (g_hash_table_lookup (ini, "PackSourceUrl"), ==, uri);
      }
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

static void
modrinth_client_overrides (void)
{
  const gchar manifest[] =
      "{\"formatVersion\":1,\"game\":\"minecraft\",\"name\":\"Layers\",\"versionId\":\"1\","
      "\"dependencies\":{\"minecraft\":\"1.21.1\"},\"files\":[{\"path\":\"mods/server.jar\","
      "\"env\":{\"client\":\"unsupported\",\"server\":\"required\"}}]}";
  g_autoptr (GBytes) metadata = g_bytes_new_static (manifest, sizeof manifest - 1);
  g_autoptr (GBytes) common = g_bytes_new_static ("common", 6);
  g_autoptr (GBytes) client = g_bytes_new_static ("client", 6);
  g_autoptr (GBytes) server = g_bytes_new_static ("server", 6);
  const MeshZipEntry entries[] = {
    { .name = "modrinth.index.json", .contents = metadata },
    { .name = "overrides/config/replace.txt", .contents = common },
    { .name = "overrides/config/keep.txt", .contents = common },
    { .name = "client-overrides/config/replace.txt", .contents = client },
    { .name = "server-overrides/config/replace.txt", .contents = server },
    { .name = "server-overrides/config/server.txt", .contents = server },
  };
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-import-layers-XXXXXX", &error);
  g_assert_no_error (error);
  g_autofree gchar *archive = g_build_filename (root, "pack.mrpack", NULL);
  g_autofree gchar *destination = g_build_filename (root, "instance", NULL);
  g_assert_true (mesh_zip_write (archive, entries, G_N_ELEMENTS (entries), NULL, NULL, NULL, &error));
  g_assert_no_error (error);
  run_import (archive, destination, TRUE, &error);
  g_assert_no_error (error);
  assert_contents (destination, ".minecraft/config/replace.txt", "client");
  assert_contents (destination, ".minecraft/config/keep.txt", "common");
  g_autofree gchar *server_config = g_build_filename (destination, ".minecraft", "config", "server.txt", NULL);
  g_autofree gchar *server_mod = g_build_filename (destination, ".minecraft", "mods", "server.jar", NULL);
  g_assert_false (g_file_test (server_config, G_FILE_TEST_EXISTS));
  g_assert_false (g_file_test (server_mod, G_FILE_TEST_EXISTS));
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

static void
curseforge_invalid_catalogue (void)
{
  const gchar *const tails[] = {
    "\"modLoaders\":[]}}",
    "\"modLoaders\":[]},\"files\":{}}",
    "\"modLoaders\":{}},\"files\":[]}",
  };
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-import-catalogue-XXXXXX", &error);
  g_assert_no_error (error);
  g_autofree gchar *archive = g_build_filename (root, "pack.zip", NULL);
  for (guint i = 0; i < G_N_ELEMENTS (tails); ++i)
    {
      g_autofree gchar *destination = g_strdup_printf ("%s/instance-%u", root, i);
      g_autofree gchar *manifest = g_strconcat (
          "{\"manifestType\":\"minecraftModpack\",\"manifestVersion\":1,\"name\":\"Invalid\","
          "\"minecraft\":{\"version\":\"1.21.1\",",
          tails[i], NULL);
      g_autoptr (GBytes) metadata = g_bytes_new_static (manifest, strlen (manifest));
      const MeshZipEntry entry = { .name = "manifest.json", .contents = metadata };
      g_assert_true (mesh_zip_write (archive, &entry, 1, NULL, NULL, NULL, &error));
      g_assert_no_error (error);
      run_import (archive, destination, TRUE, &error);
      g_assert_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA);
      g_clear_error (&error);
      g_autofree gchar *profile = g_build_filename (destination, "mmc-pack.json", NULL);
      g_assert_false (g_file_test (profile, G_FILE_TEST_EXISTS));
    }
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

static void
incompatible_provider_loaders (void)
{
  const gchar *const names[] = { "modrinth.index.json", "manifest.json" };
  const gchar *const manifests[] = {
    "{\"formatVersion\":1,\"game\":\"minecraft\",\"name\":\"Conflict\",\"versionId\":\"1\","
    "\"dependencies\":{\"minecraft\":\"1.20.1\",\"fabric-loader\":\"0.16.0\",\"neoforge\":\"47.1.106\"},\"files\":[]}",
    "{\"manifestType\":\"minecraftModpack\",\"manifestVersion\":1,\"name\":\"Conflict\","
    "\"minecraft\":{\"version\":\"1.20.1\",\"modLoaders\":["
    "{\"id\":\"fabric-0.16.0\",\"primary\":true},{\"id\":\"neoforge-47.1.106\"}]},\"files\":[]}",
  };
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-pack-conflicts-XXXXXX", &error);
  g_assert_no_error (error);
  for (guint i = 0; i < G_N_ELEMENTS (names); ++i)
    {
      g_autofree gchar *archive = g_strdup_printf ("%s/pack-%u.zip", root, i);
      g_autofree gchar *destination = g_strdup_printf ("%s/import-%u", root, i);
      g_autoptr (GBytes) bytes = g_bytes_new_static (manifests[i], strlen (manifests[i]));
      const MeshZipEntry entry = { .name = names[i], .contents = bytes };
      g_assert_true (mesh_zip_write (archive, &entry, 1, NULL, NULL, NULL, &error));
      g_assert_no_error (error);
      run_import (archive, destination, FALSE, &error);
      g_assert_error (error, G_IO_ERROR, G_IO_ERROR_EXISTS);
      g_clear_error (&error);
    }
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

static void
technic_archive (void)
{
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-technic-fixture-XXXXXX", &error);
  g_assert_no_error (error);
  g_autofree gchar *output = g_build_filename (root, "instance", NULL);
  g_autofree gchar *zip = g_build_filename (root, "technic.zip", NULL);
  const gchar *json = "{\"inheritsFrom\":\"1.7.10\",\"libraries\":[{\"name\":\"net.minecraftforge:forge:1.7.10-10.13.4.1614-1.7.10\"}]}";
  g_autoptr (GBytes) descriptor = g_bytes_new_static (json, strlen (json));
  const MeshZipEntry entry = { .name = "bin/version.json", .contents = descriptor };
  g_assert_true (mesh_zip_write (zip, &entry, 1, NULL, NULL, NULL, &error));
  g_assert_no_error (error);
  run_import (zip, output, TRUE, &error);
  g_assert_no_error (error);
  g_autoptr (GHashTable) components = mesh_pack_export_components (output, &error);
  g_assert_no_error (error);
  g_assert_cmpstr (g_hash_table_lookup (components, "net.minecraft"), ==, "1.7.10");
  g_assert_cmpstr (g_hash_table_lookup (components, "net.minecraftforge"), ==, "10.13.4.1614");
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

static GPtrArray *
managed_versions (MeshContentProvider provider, const gchar *json)
{
  g_autoptr (GError) error = NULL;
  g_autoptr (GBytes) bytes = g_bytes_new_static (json, strlen (json));
  GPtrArray *versions = mesh_managed_pack_versions_parse (provider, bytes, &error);
  g_assert_no_error (error);
  g_assert_nonnull (versions);
  return versions;
}

static void
managed_curseforge_versions (void)
{
  g_autoptr (GPtrArray) versions = managed_versions (MESH_CONTENT_CURSEFORGE,
                                                     "{\"data\":[{\"id\":9,\"fileName\":\"older.zip\",\"releaseType\":1},null,{\"id\":0},"
                                                     "{\"id\":102,\"displayName\":\"Pack 1.21.1\",\"fileName\":\"latest.zip\",\"releaseType\":2,"
                                                     "\"gameVersion\":[\"Forge\",\"1.21.1\",\"1.21\",null],\"downloadUrl\":\"https://example.test/latest.zip\"},"
                                                     "{\"id\":50,\"releaseType\":42,\"gameVersions\":[\"1.20.1\",\"Java 17\",\"\"]}]}");
  g_assert_cmpuint (versions->len, ==, 3);
  MeshManagedPackVersion *latest = versions->pdata[0];
  MeshManagedPackVersion *intermediate = versions->pdata[1];
  MeshManagedPackVersion *old = versions->pdata[2];
  g_assert_cmpstr (latest->id, ==, "102");
  g_assert_cmpstr (old->id, ==, "9");
  g_assert_cmpstr (old->name, ==, "older.zip");
  g_assert_cmpstr (intermediate->name, ==, "50");
  g_assert_cmpint (intermediate->release, ==, MESH_PACK_UNKNOWN);
  g_assert_cmpint (latest->release, ==, MESH_PACK_BETA);
  g_assert_false (latest->changelog_loaded);
  g_assert_cmpstr (latest->filename, ==, "latest.zip");
  g_assert_cmpstr (latest->uri, ==, "https://example.test/latest.zip");
  g_assert_cmpuint (g_strv_length (latest->minecraft), ==, 2);
  g_assert_cmpstr (latest->minecraft[0], ==, "1.21.1");
  g_assert_cmpstr (latest->minecraft[1], ==, "1.21");
  g_assert_cmpuint (g_strv_length (intermediate->minecraft), ==, 1);
  g_autofree gchar *label = mesh_managed_pack_version_label (latest);
  g_assert_cmpstr (label, ==, "Pack 1.21.1 [Beta]");
  g_assert_cmpint (mesh_managed_pack_version_find (versions, " 9 ", FALSE), ==, 2);
  g_assert_cmpint (mesh_managed_pack_version_find (versions, "Pack 1.21.1", TRUE), ==, 0);
  g_assert_cmpint (mesh_managed_pack_version_find (versions, "missing", TRUE), ==, -1);
  g_assert_cmpint (mesh_managed_pack_version_find (versions, " ", FALSE), ==, -1);
}

static void
managed_modrinth_versions (void)
{
  g_autoptr (GPtrArray) versions = managed_versions (MESH_CONTENT_MODRINTH,
                                                     "[{\"id\":\"current\",\"name\":\"Evening Pack\",\"version_number\":\"2.3\",\"version_type\":\"release\","
                                                     "\"game_versions\":[\"1.20.4\"],\"changelog\":\"Bug fixes\","
                                                     "\"files\":[{\"filename\":\"extras.zip\",\"url\":\"https://example.test/extras.zip\"},"
                                                     "{\"filename\":\"pack.mrpack\",\"url\":\"https://example.test/pack.mrpack\",\"primary\":true}]},"
                                                     "{\"id\":\"preview\",\"version_number\":\"2.4-preview\",\"version_type\":\"alpha\"},{\"id\":\"\"}]");
  g_assert_cmpuint (versions->len, ==, 2);
  MeshManagedPackVersion *current = versions->pdata[0];
  MeshManagedPackVersion *preview = versions->pdata[1];
  g_assert_cmpstr (current->id, ==, "current");
  g_assert_cmpstr (current->filename, ==, "pack.mrpack");
  g_assert_cmpstr (current->uri, ==, "https://example.test/pack.mrpack");
  g_assert_cmpstr (current->changelog, ==, "Bug fixes");
  g_assert_true (current->changelog_loaded);
  g_assert_cmpstr (preview->name, ==, "2.4-preview");
  g_assert_cmpint (preview->release, ==, MESH_PACK_ALPHA);
  g_assert_null (preview->uri);
  g_assert_cmpstr (preview->changelog, ==, "");
  g_autofree gchar *label = mesh_managed_pack_version_label (current);
  g_assert_cmpstr (label, ==, "Evening Pack for 1.20.4 — 2.3 [Release]");
}

static void
managed_changelog_and_invalid_response (void)
{
  g_autoptr (GError) error = NULL;
  g_autoptr (GBytes) changelog = g_bytes_new_static ("{\"data\":\"<p>Changes</p>\"}", strlen ("{\"data\":\"<p>Changes</p>\"}"));
  g_autofree gchar *body = mesh_managed_pack_changelog_parse (changelog, &error);
  g_assert_no_error (error);
  g_assert_cmpstr (body, ==, "<p>Changes</p>");
  g_autoptr (GBytes) unexpected = g_bytes_new_static ("{}", 2);
  g_autoptr (GPtrArray) versions = mesh_managed_pack_versions_parse (MESH_CONTENT_CURSEFORGE, unexpected, &error);
  g_assert_null (versions);
  g_assert_nonnull (error);
  g_clear_error (&error);
  g_autoptr (GBytes) broken = g_bytes_new_static ("{", 1);
  versions = mesh_managed_pack_versions_parse (MESH_CONTENT_MODRINTH, broken, &error);
  g_assert_null (versions);
  g_assert_nonnull (error);
}

static void
other_catalogues (void)
{
  g_autoptr (GError) error = NULL;
  const gchar *atl = "{\"version\":\"1.0\",\"minecraft\":\"1.12.2\",\"mods\":[{\"file\":\"mod.jar\",\"url\":\"https://example.org/mod.jar\",\"download\":\"direct\"}]}";
  g_autoptr (GBytes) atl_bytes = g_bytes_new_static (atl, strlen (atl));
  g_autoptr (JsonObject) atl_version = mesh_atl_manifest_parse (atl_bytes, &error);
  g_assert_no_error (error);
  g_assert_cmpstr (json_object_get_string_member (atl_version, "minecraft"), ==, "1.12.2");
  const gchar *solder = "{\"minecraft\":\"1.7.10\",\"mods\":[{\"name\":\"test\",\"version\":\"1\",\"md5\":\"\",\"url\":\"https://example.org/mod.zip\"}]}";
  g_autoptr (GBytes) solder_bytes = g_bytes_new_static (solder, strlen (solder));
  g_autoptr (MeshSolderBuild) build = mesh_solder_build_parse (solder_bytes, &error);
  g_assert_no_error (error);
  g_assert_cmpstr (build->minecraft, ==, "1.7.10");
  g_assert_cmpuint (build->mods->len, ==, 1);
  const gchar *ftb = "<modpacks><modpack name='Pack' version='1.0' mcVersion='1.7.10' dir='pack' url='pack.zip' oldVersions='0.9;;1.0'/></modpacks>";
  g_autoptr (GBytes) ftb_bytes = g_bytes_new_static (ftb, strlen (ftb));
  g_autoptr (GPtrArray) packs = mesh_ftb_catalogue_parse (ftb_bytes, MESH_FTB_PRIVATE, "code", &error);
  g_assert_no_error (error);
  g_assert_cmpuint (packs->len, ==, 1);
  const MeshFtbPack *pack = packs->pdata[0];
  g_assert_cmpstr (pack->code, ==, "code");
  g_assert_cmpstr (pack->old_versions[1], ==, "1.0");
  g_assert_true (pack->bugged);
  g_autoptr (GBytes) filtered = g_bytes_new_static ("a b\nc\t\rd", 8);
  g_autoptr (GBytes) compact = g_bytes_new_static ("abcd", 4);
  g_assert_cmphex (mesh_flame_fingerprint_bytes (filtered), ==, mesh_flame_fingerprint_bytes (compact));
}

gint
main (gint argc, gchar **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add_func ("/pack-contents/round-trip", round_trip);
  g_test_add_func ("/pack-contents/invalid-manifest", invalid_manifest);
  g_test_add_func ("/pack-contents/normalize", normalize);
  g_test_add_func ("/pack-contents/stale", stale);
  g_test_add_func ("/pack-contents/provider-round-trip", provider_round_trip);
  g_test_add_func ("/pack-contents/export/loader-formats", provider_loader_formats);
  g_test_add_func ("/pack-contents/export/content-formats", provider_content_formats);
  g_test_add_func ("/pack-contents/export/invalid-preserves-existing", invalid_export_preserves_destination);
  g_test_add_func ("/pack-contents/export/extensions", provider_extensions);
  g_test_add_func ("/pack-contents/export/selection-persistence", export_selection_persistence);
  g_test_add_func ("/pack-contents/export/selection-tree", export_selection_tree);
  g_test_add_func ("/pack-contents/export/modrinth-duplicate-target", modrinth_duplicate_target);
  g_test_add_func ("/pack-contents/export/cancel-preserves-existing", cancelled_export_preserves_destination);
  g_test_add_func ("/pack-contents/provider-trust-prompt", provider_trust_prompt);
  g_test_add_func ("/pack-contents/import/provider-archive-root", provider_archive_root);
  g_test_add_func ("/pack-contents/import/modrinth-client-overrides", modrinth_client_overrides);
  g_test_add_func ("/pack-contents/import/curseforge-invalid-catalogue", curseforge_invalid_catalogue);
  g_test_add_func ("/pack-contents/native-round-trip", native_round_trip);
  g_test_add_func ("/pack-contents/incompatible-provider-loaders", incompatible_provider_loaders);
  g_test_add_func ("/pack-contents/technic-archive", technic_archive);
  g_test_add_func ("/pack-contents/other-catalogues", other_catalogues);
  g_test_add_func ("/pack-contents/managed/curseforge", managed_curseforge_versions);
  g_test_add_func ("/pack-contents/managed/modrinth", managed_modrinth_versions);
  g_test_add_func ("/pack-contents/managed/changelog-and-invalid-response", managed_changelog_and_invalid_response);
  return g_test_run ();
}
