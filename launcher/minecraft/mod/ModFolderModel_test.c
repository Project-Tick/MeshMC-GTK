#include "FileSystem.h"
#include "MMCZip.h"
#include "ModFolderModel.h"
#include "PackwizSidecar.h"

static void
put (const gchar *root, const gchar *relative, const gchar *contents)
{
  g_autofree gchar *path = g_build_filename (root, relative, NULL);
  g_autoptr (GBytes) bytes = g_bytes_new (contents, strlen (contents));
  g_autoptr (GError) error = NULL;
  g_assert_true (mesh_fs_write (path, bytes, &error));
  g_assert_no_error (error);
}

static void
copy_folder (void)
{
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-mod-folder-XXXXXX", &error);
  g_assert_no_error (error);
  g_autofree gchar *source = g_build_filename (root, "test_folder", NULL);
  put (source, "pack.mcmeta", "{}");
  put (source, "assets/data", "example");
  for (guint i = 0; i < 2; ++i)
    {
      g_autofree gchar *destination = g_build_filename (root, i == 0 ? "first" : "second", NULL);
      g_autofree gchar *input = i == 0 ? g_strdup (source) : g_strconcat (source, G_DIR_SEPARATOR_S, NULL);
      g_autoptr (MeshModFolder) folder = mesh_mod_folder_new (destination, MESH_MOD_FOLDER_MODS);
      g_assert_true (mesh_mod_folder_install (folder, input, &error));
      g_assert_no_error (error);
      g_autofree gchar *meta = g_build_filename (destination, "test_folder", "pack.mcmeta", NULL);
      g_autofree gchar *assets = g_build_filename (destination, "test_folder", "assets", "data", NULL);
      g_assert_true (g_file_test (meta, G_FILE_TEST_IS_REGULAR));
      g_assert_true (g_file_test (assets, G_FILE_TEST_IS_REGULAR));
    }
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

static void
mod_install_and_sidecars (void)
{
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-mod-metadata-XXXXXX", &error);
  g_assert_no_error (error);
  g_autofree gchar *source = g_build_filename (root, "mymod.jar", NULL);
  g_autofree gchar *target = g_build_filename (root, "mods", NULL);
  static const gchar fabric[] = "{\"schemaVersion\":1,\"id\":\"mod\",\"name\":\"Fabric example\",\"version\":\"2.1\",\"authors\":[{\"name\":\"Dev\"}]}";
  g_autoptr (GBytes) metadata = g_bytes_new_static (fabric, sizeof fabric - 1);
  const MeshZipEntry input = { .name = "fabric.mod.json", .contents = metadata };
  g_assert_true (mesh_zip_write (source, &input, 1, NULL, NULL, NULL, &error));
  g_assert_no_error (error);
  g_autoptr (MeshModFolder) folder = mesh_mod_folder_new (target, MESH_MOD_FOLDER_MODS);
  g_assert_true (mesh_mod_folder_install (folder, source, &error));
  g_assert_no_error (error);
  GListModel *model = mesh_mod_folder_model (folder);
  g_assert_cmpuint (g_list_model_get_n_items (model), ==, 1);
  g_autoptr (MeshMod) mod = g_list_model_get_item (model, 0);
  g_assert_cmpstr (mesh_mod_name (mod), ==, "Fabric example");
  g_assert_cmpstr (mesh_mod_details (mod)->version, ==, "2.1");
  g_assert_cmpstr (mesh_mod_details (mod)->authors[0], ==, "Dev");
  g_assert_true (mesh_mod_folder_set_enabled (folder, 0, FALSE, &error));
  g_assert_no_error (error);
  g_assert_false (mesh_mod_enabled (mod));
  g_assert_cmpstr (mesh_mod_id (mod), ==, "mymod.jar.disabled");
  MeshModMetadataIndex *index = mesh_mod_folder_metadata (folder);
  g_autoptr (MeshModOrigin) origin = mesh_mod_metadata_index_get (index, mesh_mod_id (mod));
  g_assert_nonnull (origin);
  g_assert_cmpstr (origin->platform, ==, "local");
  g_assert_cmpuint (strlen (origin->sha1), ==, 40);

  MeshModOrigin remote = { .filename = "other.jar", .platform = "modrinth", .project_id = "project", .version_id = "id", .slug = "mymod", .name = "Mod \"Two\"", .version_number = "1.1", .hash_format = "sha512", .hash = "abcdef" };
  g_assert_true (mesh_mod_metadata_index_put (index, &remote, &error));
  g_assert_no_error (error);
  g_assert_true (mesh_mod_metadata_index_load (index, &error));
  g_assert_no_error (error);
  g_autoptr (MeshModOrigin) saved = mesh_mod_metadata_index_find_project (index, "modrinth", "project");
  g_assert_nonnull (saved);
  g_assert_cmpstr (saved->name, ==, remote.name);
  g_assert_cmpstr (saved->version_number, ==, "1.1");
  g_assert_null (saved->sha1);
  g_assert_cmpstr (saved->hash_format, ==, "sha512");
  g_assert_true (mesh_mod_folder_delete (folder, 0, &error));
  g_assert_no_error (error);
  g_assert_cmpuint (g_list_model_get_n_items (model), ==, 0);
  g_autoptr (MeshModOrigin) surviving = mesh_mod_metadata_index_get (index, "other.jar");
  g_assert_nonnull (surviving);

  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add_func ("/mod-folder/copy-directory", copy_folder);
  g_test_add_func ("/mod-folder/installation-and-provenance", mod_install_and_sidecars);
  return g_test_run ();
}
