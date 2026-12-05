#include "mesh-file-system.h"
#include "mesh-file-ignore-proxy.h"
#include "mesh-instance-import-task.h"
#include "mesh-icon-list.h"
#include "mesh-icon-engine.h"
#include "mesh-pack-contents.h"
#include "mesh-atl-pack-manifest.h"
#include "mesh-flame-fingerprint.h"
#include "mesh-flame-pack-export-task.h"
#include "mesh-ftb-pack-fetch-task.h"
#include "mesh-modrinth-pack-export-task.h"
#include "mesh-solder-pack-manifest.h"
#include "mesh-ini-file.h"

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
run_import_with_prompt (const gchar *archive, const gchar *stage, gboolean trust, MeshPackPromptFunc prompt,
                        gpointer data, GError **error)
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
  put (source, ".minecraft/options.txt", "excluded");
  g_autoptr (MeshFileIgnore) filter = mesh_file_ignore_new (source);
  mesh_file_ignore_set_blocked (filter, (const gchar *const[]){ ".minecraft/options.txt", NULL });
  g_autoptr (GdkPixbuf) icon = gdk_pixbuf_new (GDK_COLORSPACE_RGB, TRUE, 8, 16, 16);
  gdk_pixbuf_fill (icon, 0xaa3355ff);
  g_autofree gchar *external_icon = g_build_filename (root, "archived.png", NULL);
  g_assert_true (gdk_pixbuf_save (icon, external_icon, "png", &error, NULL));
  g_assert_no_error (error);
  const MeshZipEntry extra = { .name = "archived.png", .source = external_icon };
  g_assert_true (mesh_zip_compress_directory_with_files (zip, source, "Wrapped Instance", mesh_file_ignore_path,
                                                       filter, &extra, 1, &error));
  g_assert_no_error (error);
  g_autofree gchar *source_icon = g_build_filename (source, "archived.png", NULL);
  g_assert_false (g_file_test (source_icon, G_FILE_TEST_EXISTS));
  run_import (zip, destination, FALSE, &error);
  g_assert_no_error (error);
  assert_contents (destination, "mmc-pack.json", profile);
  assert_contents (destination, ".minecraft/config/custom.txt", "included");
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
      g_autofree gchar *file = g_strdup_printf ("export-%u.zip", i);
      g_autofree gchar *export = g_build_filename (root, file, NULL);
      const MeshPackExportOptions options = { .instance_root = trusted, .game_root = source, .output = export, .name = "Export", .version = "1", .exclude = exclude_mods };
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
  g_test_add_func ("/pack-contents/provider-trust-prompt", provider_trust_prompt);
  g_test_add_func ("/pack-contents/native-round-trip", native_round_trip);
  g_test_add_func ("/pack-contents/incompatible-provider-loaders", incompatible_provider_loaders);
  g_test_add_func ("/pack-contents/technic-archive", technic_archive);
  g_test_add_func ("/pack-contents/other-catalogues", other_catalogues);
  return g_test_run ();
}
