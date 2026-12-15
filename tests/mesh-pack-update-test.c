#include "mesh-instance-import-task.h"
#include "mesh-minecraft-instance.h"
#include "mesh-mod-metadata-index.h"
#include "mesh-pack-contents.h"

typedef struct
{
  gchar *root, *instance, *game;
  MeshInstanceList *list;
  MeshInstance *loaded;
  GMainContext *context;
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
assert_file (const gchar *root, const gchar *relative, const gchar *expected)
{
  g_autofree gchar *path = g_build_filename (root, relative, NULL);
  if (!expected)
    {
      g_assert_false (g_file_test (path, G_FILE_TEST_EXISTS));
      return;
    }
  g_autofree gchar *contents = NULL;
  g_autoptr (GError) error = NULL;
  g_assert_true (g_file_get_contents (path, &contents, NULL, &error));
  g_assert_no_error (error);
  g_assert_cmpstr (contents, ==, expected);
}

static void
record_paths (const gchar *root, const gchar *const *paths)
{
  g_autoptr (GError) error = NULL;
  g_autoptr (GPtrArray) entries = g_ptr_array_new ();
  for (; *paths; ++paths)
    g_ptr_array_add (entries, (gpointer) *paths);
  g_assert_true (mesh_pack_contents_write (root, entries, &error));
  g_assert_no_error (error);
}

static void
assert_paths (const gchar *root, const gchar *const *expected)
{
  g_autoptr (GError) error = NULL;
  g_autoptr (GPtrArray) paths = mesh_pack_contents_read (root, &error);
  g_assert_no_error (error);
  g_assert_nonnull (paths);
  g_assert_cmpuint (paths->len, ==, g_strv_length ((gchar **) expected));
  for (guint i = 0; i < paths->len; ++i)
    g_assert_cmpstr (paths->pdata[i], ==, expected[i]);
}

static void
setup_game (Fixture *f, const gchar *game)
{
  /* Keep file monitors and task callbacks local to this fixture. */
  f->context = g_main_context_new ();
  g_main_context_push_thread_default (f->context);
  g_autoptr (GError) error = NULL;
  f->root = g_dir_make_tmp ("meshmc-managed-update-XXXXXX", &error);
  g_assert_no_error (error);
  g_autofree gchar *instances = g_build_filename (f->root, "instances", NULL);
  g_autofree gchar *groups = g_build_filename (f->root, "groups.json", NULL);
  f->instance = g_build_filename (instances, "example", NULL);
  f->game = g_build_filename (f->instance, game, NULL);
  put (f->instance, "instance.cfg",
       "InstanceType=OneSix\nname=My pack\niconKey=gold\nOverrideMemory=true\nMaxMemAlloc=4096\n"
       "totalTimePlayed=123\nPackProvider=modrinth\nPackVersionLabel=old\nPackIconUrl=old-icon\n"
       "PackUpdateUrl=https://example.invalid/manual\n");
  put (f->instance, "mmc-pack.json",
       "{\"formatVersion\":1,\"components\":[{\"uid\":\"net.minecraft\",\"version\":\"1.20.1\"}]}");
  put (f->game, "config/managed.txt", "old");
  record_paths (f->instance, (const gchar *[]){ "config/managed.txt", NULL });
  MeshInstanceProvider provider = mesh_minecraft_instance_provider (f->root, NULL);
  f->list = mesh_instance_list_new (NULL, instances, groups, &provider, &error);
  g_assert_no_error (error);
  f->loaded = mesh_instance_list_find (f->list, "example");
  g_assert_true (MESH_IS_MINECRAFT_INSTANCE (f->loaded));
  g_assert_cmpstr (mesh_instance_path (f->loaded, MESH_INSTANCE_GAME_ROOT), ==, f->game);
  g_assert_true (mesh_instance_list_set_group (f->list, "example", "Private", &error));
  g_assert_no_error (error);
}

static void
setup (Fixture *f, gconstpointer data)
{
  (void) data;
  setup_game (f, ".minecraft");
}

static void
setup_legacy_game (Fixture *f, gconstpointer data)
{
  (void) data;
  setup_game (f, "minecraft");
}

static void
teardown (Fixture *f, gconstpointer data)
{
  (void) data;
  g_clear_object (&f->loaded);
  g_clear_object (&f->list);
  g_autoptr (GError) error = NULL;
  g_assert_true (mesh_fs_remove (f->root, &error));
  g_assert_no_error (error);
  g_free (f->game);
  g_free (f->instance);
  g_free (f->root);
  g_main_context_pop_thread_default (f->context);
  g_main_context_unref (f->context);
}

typedef struct
{
  GMainLoop *loop;
  gchar *id;
  GError *error;
} Update;

static void
completed (GObject *source, GAsyncResult *result, gpointer data)
{
  Update *update = data;
  update->id = mesh_instance_list_run_finish (MESH_INSTANCE_LIST (source), result, &update->error);
  g_main_loop_quit (update->loop);
}

static void
run_update (Fixture *f, MeshInstanceTask *task, GCancellable *cancel, GError **error)
{
  mesh_instance_task_configure (task, &(MeshInstanceTaskOptions){
                                          .name = "Archive name",
                                          .icon = "default",
                                          .group = "Other",
                                          .override_instance = "example",
                                      });
  g_autoptr (GMainLoop) loop = g_main_loop_new (f->context, FALSE);
  Update update = { .loop = loop };
  mesh_instance_list_run_async (f->list, task, cancel, completed, &update);
  g_main_loop_run (loop);
  g_autofree gchar *id = update.id;
  if (update.error)
    {
      g_assert_null (id);
      g_propagate_error (error, update.error);
    }
  else
    g_assert_cmpstr (id, ==, "example");
  g_assert_false (mesh_instance_is_applying_pack_update (f->loaded));
  const gchar *staging = mesh_instance_task_options (task)->staging_path;
  if (staging)
    g_assert_false (g_file_test (staging, G_FILE_TEST_EXISTS));
}

typedef struct
{
  const gchar *path, *text;
} PackedFile;

static MeshInstanceTask *
archive_task (Fixture *f, const PackedFile *files, gsize count)
{
  const gchar *manifest = "{\"formatVersion\":1,\"game\":\"minecraft\",\"name\":\"New Pack\",\"versionId\":\"2.0\","
                          "\"dependencies\":{\"minecraft\":\"1.21.1\"},\"files\":[]}";
  g_autoptr (GBytes) json = g_bytes_new_static (manifest, strlen (manifest));
  g_autoptr (GPtrArray) names = g_ptr_array_new_with_free_func (g_free);
  g_autoptr (GPtrArray) bytes = g_ptr_array_new_with_free_func ((GDestroyNotify) g_bytes_unref);
  g_autofree MeshZipEntry *entries = g_new0 (MeshZipEntry, count + 1);
  entries[0] = (MeshZipEntry){ .name = "modrinth.index.json", .contents = json };
  for (gsize i = 0; i < count; ++i)
    {
      gchar *name = g_strconcat ("overrides/", files[i].path, NULL);
      GBytes *body = g_bytes_new_static (files[i].text, strlen (files[i].text));
      g_ptr_array_add (names, name);
      g_ptr_array_add (bytes, body);
      entries[i + 1] = (MeshZipEntry){ .name = name, .contents = body };
    }
  g_autofree gchar *archive = g_build_filename (f->root, "update.mrpack", NULL);
  g_autoptr (GError) error = NULL;
  g_assert_true (mesh_zip_write (archive, entries, count + 1, NULL, NULL, NULL, &error));
  g_assert_no_error (error);
  return mesh_instance_import_task_new (&(MeshInstanceImportOptions){ .source = archive, .trusted_source = TRUE });
}

static void
apply_archive (Fixture *f, const PackedFile *files, gsize count, GError **error)
{
  g_autoptr (MeshInstanceTask) task = archive_task (f, files, count);
  run_update (f, task, NULL, error);
}

static void
preserves_settings (Fixture *f, gconstpointer data)
{
  (void) data;
  g_autoptr (GError) error = NULL;
  const PackedFile files[] = { { "config/managed.txt", "new" } };
  apply_archive (f, files, G_N_ELEMENTS (files), &error);
  g_assert_no_error (error);
  assert_file (f->game, "config/managed.txt", "new");
  g_autoptr (MeshInstance) current = mesh_instance_list_find (f->list, "example");
  g_assert_true (current == f->loaded);
  g_assert_cmpstr (mesh_instance_list_group (f->list, "example"), ==, "Private");
  g_autofree gchar *name = mesh_instance_name (current);
  g_autofree gchar *icon = mesh_instance_icon (current);
  g_autofree gchar *version = mesh_instance_pack_field (current, "PackVersionLabel");
  g_autofree gchar *old_icon = mesh_instance_pack_field (current, "PackIconUrl");
  g_autofree gchar *update_url = mesh_instance_pack_field (current, "PackUpdateUrl");
  g_assert_cmpstr (name, ==, "My pack");
  g_assert_cmpstr (icon, ==, "gold");
  g_assert_cmpint (mesh_instance_setting_integer (current, "MaxMemAlloc"), ==, 4096);
  g_assert_cmpint (mesh_instance_total_playtime (current), ==, 123);
  g_assert_cmpstr (version, ==, "2.0");
  g_assert_cmpstr (old_icon, ==, "");
  g_assert_cmpstr (update_url, ==, "https://example.invalid/manual");
  MeshPackProfile *profile = mesh_minecraft_instance_profile (MESH_MINECRAFT_INSTANCE (current));
  g_autoptr (MeshComponent) component = mesh_pack_profile_lookup (profile, "net.minecraft");
  g_assert_nonnull (component);
  g_assert_cmpstr (mesh_component_version (component), ==, "1.21.1");
}

static void
preserves_saves (Fixture *f, gconstpointer data)
{
  (void) data;
  put (f->game, "saves/Existing/level.dat", "my save");
  put (f->game, "saves/Retired/level.dat", "old save");
  record_paths (f->instance, (const gchar *[]){ "saves/Retired/level.dat", NULL });
  const PackedFile files[] = {
    { "saves/Existing/level.dat", "archive copy" },
    { "saves/Tutorial/level.dat", "new tutorial" },
  };
  g_autoptr (GError) error = NULL;
  apply_archive (f, files, G_N_ELEMENTS (files), &error);
  g_assert_no_error (error);
  assert_file (f->game, "saves/Existing/level.dat", "my save");
  assert_file (f->game, "saves/Retired/level.dat", "old save");
  assert_file (f->game, "saves/Tutorial/level.dat", "new tutorial");
  assert_paths (f->instance, (const gchar *[]){ "saves/Tutorial/level.dat", NULL });
}

static void
preserves_disabled (Fixture *f, gconstpointer data)
{
  gboolean disabled = data != NULL;
  const gchar *active = "mods/retained.jar";
  const gchar *inactive = "mods/retained.jar.disabled";
  put (f->game, disabled ? inactive : active, "old");
  record_paths (f->instance, (const gchar *[]){ disabled ? active : inactive, NULL });
  const PackedFile files[] = { { disabled ? active : inactive, "new" } };
  g_autoptr (GError) error = NULL;
  apply_archive (f, files, G_N_ELEMENTS (files), &error);
  g_assert_no_error (error);
  assert_file (f->game, disabled ? inactive : active, "new");
  assert_file (f->game, disabled ? active : inactive, NULL);
  assert_paths (f->instance, (const gchar *[]){ disabled ? inactive : active, NULL });
}

static void
stale_files_and_sidecar (Fixture *f, gconstpointer data)
{
  (void) data;
  put (f->game, "mods/retired.jar.disabled", "old mod");
  put (f->game, "mods/personal.jar", "my mod");
  record_paths (f->instance, (const gchar *[]){ "mods/retired.jar", "config/managed.txt", NULL });
  g_autofree gchar *mods = g_build_filename (f->game, "mods", NULL);
  g_autoptr (MeshModMetadataIndex) index = mesh_mod_metadata_index_new (mods);
  g_autoptr (GError) error = NULL;
  MeshModOrigin retired = { .filename = "retired.jar", .platform = "modrinth", .project_id = "retired", .version_id = "1", .name = "Retired" };
  MeshModOrigin personal = { .filename = "personal.jar", .platform = "modrinth", .project_id = "personal", .version_id = "1", .name = "Personal" };
  g_assert_true (mesh_mod_metadata_index_put (index, &retired, &error));
  g_assert_true (mesh_mod_metadata_index_put (index, &personal, &error));
  g_autofree gchar *retired_sidecar = mesh_mod_metadata_index_sidecar (index, "retired.jar");
  g_autofree gchar *personal_sidecar = mesh_mod_metadata_index_sidecar (index, "personal.jar");
  g_assert_no_error (error);
  g_assert_true (g_file_test (retired_sidecar, G_FILE_TEST_IS_REGULAR));
  g_assert_true (g_file_test (personal_sidecar, G_FILE_TEST_IS_REGULAR));

  const PackedFile files[] = { { "config/new.txt", "replacement" } };
  apply_archive (f, files, G_N_ELEMENTS (files), &error);
  g_assert_no_error (error);
  assert_file (f->game, "mods/retired.jar.disabled", NULL);
  assert_file (f->game, "config/managed.txt", NULL);
  assert_file (f->game, "mods/personal.jar", "my mod");
  g_assert_false (g_file_test (retired_sidecar, G_FILE_TEST_EXISTS));
  g_assert_true (g_file_test (personal_sidecar, G_FILE_TEST_IS_REGULAR));
  assert_paths (f->instance, (const gchar *[]){ "config/new.txt", NULL });
}

static void
file_conflict_keeps_original (Fixture *f, gconstpointer data)
{
  (void) data;
  put (f->game, "blocked", "personal file");
  const PackedFile files[] = { { "config/managed.txt", "new" }, { "blocked/inside.txt", "nested" } };
  g_autoptr (GError) error = NULL;
  apply_archive (f, files, G_N_ELEMENTS (files), &error);
  g_assert_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_FILENAME);
  assert_file (f->game, "blocked", "personal file");
  assert_file (f->game, "config/managed.txt", "old");
  assert_paths (f->instance, (const gchar *[]){ "config/managed.txt", NULL });
  g_autofree gchar *version = mesh_instance_pack_field (f->loaded, "PackVersionLabel");
  g_assert_cmpstr (version, ==, "old");
}

typedef enum
{
  MISSING_PROFILE,
  BAD_MANIFEST,
  CANCEL_STAGED
} StagingFailure;

static gboolean
incomplete_staging (MeshInstanceTask *task, gpointer data, GCancellable *cancel, GError **error)
{
  const StagingFailure failure = GPOINTER_TO_INT (data);
  const gchar *root = mesh_instance_task_options (task)->staging_path;
  put (root, ".minecraft/config/managed.txt", "staged replacement");
  put (root, "instance.cfg", "PackVersionLabel=uncommitted\n");
  if (failure == BAD_MANIFEST)
    put (root, "pack-contents.json", "{\"formatVersion\":2,\"paths\":[]}");
  else
    record_paths (root, (const gchar *[]){ "config/managed.txt", NULL });
  if (failure == CANCEL_STAGED)
    g_cancellable_cancel (cancel);
  (void) error;
  return TRUE;
}

static void
staging_failure_keeps_original (Fixture *f, gconstpointer data)
{
  const StagingFailure failure = GPOINTER_TO_INT (data);
  g_autoptr (MeshInstanceTask) task = mesh_pack_install_task_new (incomplete_staging, GINT_TO_POINTER (failure), NULL);
  g_autoptr (GCancellable) cancel = g_cancellable_new ();
  g_autoptr (GError) error = NULL;
  run_update (f, task, cancel, &error);
  GIOErrorEnum code = failure == MISSING_PROFILE ? G_IO_ERROR_NOT_FOUND : failure == BAD_MANIFEST ? G_IO_ERROR_INVALID_DATA
                                                                                                  : G_IO_ERROR_CANCELLED;
  g_assert_cmpint (g_error_matches (error, G_IO_ERROR, code), ==, TRUE);
  assert_file (f->game, "config/managed.txt", "old");
  assert_paths (f->instance, (const gchar *[]){ "config/managed.txt", NULL });
}

static void
start_while_staged (const MeshPackPrompt *prompt, GTask *reply, gpointer data)
{
  g_assert_nonnull (prompt->untrusted);
  mesh_instance_set_running (MESH_INSTANCE (data), TRUE);
  g_task_return_boolean (reply, TRUE);
}

static gboolean
staging_with_prompt (MeshInstanceTask *task, gpointer data, GCancellable *cancel, GError **error)
{
  (void) data;
  if (!incomplete_staging (task, GINT_TO_POINTER (MISSING_PROFILE), cancel, error))
    return FALSE;
  const gchar *root = mesh_instance_task_options (task)->staging_path;
  put (root, "mmc-pack.json", "{\"formatVersion\":1,\"components\":[]}");
  const MeshPackPrompt prompt = { .untrusted = (const gchar *[]){ "mods/fixture.jar", NULL } };
  return mesh_pack_prompt (task, &prompt, cancel, error);
}

static void
starts_during_staging (Fixture *f, gconstpointer data)
{
  (void) data;
  g_autoptr (MeshInstanceTask) task = mesh_pack_install_task_new (staging_with_prompt, NULL, NULL);
  mesh_pack_set_prompt (task, start_while_staged, f->loaded, NULL);
  g_autoptr (GError) error = NULL;
  run_update (f, task, NULL, &error);
  g_assert_error (error, G_IO_ERROR, G_IO_ERROR_BUSY);
  g_assert_true (mesh_instance_is_running (f->loaded));
  mesh_instance_set_running (f->loaded, FALSE);
  assert_file (f->game, "config/managed.txt", "old");
}

static void
change_roots_while_staged (const MeshPackPrompt *prompt, GTask *reply, gpointer data)
{
  Fixture *f = data;
  g_assert_nonnull (prompt->untrusted);
  g_autofree gchar *new_root = g_build_filename (f->root, "new-instances", NULL);
  g_autoptr (GError) error = NULL;
  g_assert_true (mesh_instance_list_set_roots (f->list, new_root, NULL, &error));
  g_assert_no_error (error);
  g_task_return_boolean (reply, TRUE);
}

static void
roots_change_during_staging (Fixture *f, gconstpointer data)
{
  (void) data;
  g_autoptr (MeshInstanceTask) task = mesh_pack_install_task_new (staging_with_prompt, NULL, NULL);
  mesh_pack_set_prompt (task, change_roots_while_staged, f, NULL);
  g_autoptr (GError) error = NULL;
  run_update (f, task, NULL, &error);
  g_assert_error (error, G_IO_ERROR, G_IO_ERROR_BUSY);
  g_assert_cmpint (mesh_instance_status (f->loaded), ==, MESH_INSTANCE_GONE);
  assert_file (f->game, "config/managed.txt", "old");
}

gint
main (gint argc, gchar **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add ("/pack-update/settings-and-profile", Fixture, NULL, setup, preserves_settings, teardown);
  g_test_add ("/pack-update/legacy-game-directory", Fixture, NULL, setup_legacy_game, preserves_settings, teardown);
  g_test_add ("/pack-update/saves", Fixture, NULL, setup, preserves_saves, teardown);
  g_test_add ("/pack-update/keeps-disabled-mod", Fixture, GINT_TO_POINTER (TRUE), setup, preserves_disabled, teardown);
  g_test_add ("/pack-update/keeps-enabled-mod", Fixture, NULL, setup, preserves_disabled, teardown);
  g_test_add ("/pack-update/stale-files-and-sidecar", Fixture, NULL, setup, stale_files_and_sidecar, teardown);
  g_test_add ("/pack-update/file-conflict", Fixture, NULL, setup, file_conflict_keeps_original, teardown);
  g_test_add ("/pack-update/staging/missing-profile", Fixture, GINT_TO_POINTER (MISSING_PROFILE), setup, staging_failure_keeps_original, teardown);
  g_test_add ("/pack-update/staging/bad-manifest", Fixture, GINT_TO_POINTER (BAD_MANIFEST), setup, staging_failure_keeps_original, teardown);
  g_test_add ("/pack-update/staging/cancel", Fixture, GINT_TO_POINTER (CANCEL_STAGED), setup, staging_failure_keeps_original, teardown);
  g_test_add ("/pack-update/staging/instance-starts", Fixture, NULL, setup, starts_during_staging, teardown);
  g_test_add ("/pack-update/staging/instance-directory-changes", Fixture, NULL, setup, roots_change_during_staging, teardown);
  return g_test_run ();
}
