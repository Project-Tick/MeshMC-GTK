#include "mesh-content-provider-model.h"
#include "mesh-file-system.h"
#include "mesh-ftb-app-pages.h"

static void
put (const gchar *root, const gchar *relative, const gchar *text)
{
  g_autofree gchar *path = g_build_filename (root, relative, NULL);
  g_autoptr (GBytes) bytes = g_bytes_new (text, strlen (text));
  g_autoptr (GError) error = NULL;
  g_assert_true (mesh_fs_write (path, bytes, &error));
  g_assert_no_error (error);
}

static const MeshFtbAppPack *
pack_of (MeshContentProject *row)
{
  return g_object_get_data (G_OBJECT (row), "mesh-ftba-pack");
}

static void
scan (void)
{
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-ftba-scan-XXXXXX", &error);
  g_assert_no_error (error);
  g_autofree gchar *app = g_build_filename (root, "app", NULL);
  g_autofree gchar *instances = g_build_filename (root, "app", "instances", NULL);
  put (app, "storage/settings.json", "{\"instanceLocation\": \"instances\"}");

  put (instances, "beta/instance.json",
       "{\"name\": \"beta pack\", \"mcVersion\": \"1.20.1\", \"modLoader\": \"beta\", \"installComplete\": true}");
  put (instances, "beta/.ftbapp/logo", "\x01PNGDATA");
  put (app, "bin/versions/beta/beta.json",
       "{\"libraries\": [{\"name\": \"net.fabricmc:fabric-loader:0.16.0\"}]}");

  put (instances, "Delta/instance.json",
       "{\"id\": 21, \"name\": \"Delta\", \"mcVersion\": \"1.21.1\", \"modLoader\": \"delta\", \"authors\": [\"Solo\"]}");
  put (app, "bin/versions/delta/delta.json",
       "{\"libraries\": [{\"name\": \"com.example:shared:1.0\"}],"
       "\"arguments\": {\"game\": [\"--fml.forgeVersion\", \"47.2.0\"]}}");

  put (instances, "Gamma/instance.json",
       "{\"name\": \"Gamma\", \"mcVersion\": \"1.21.1\", \"modLoader\": \"gamma\", \"description\": \"gamma desc\"}");
  put (app, "bin/versions/gamma/gamma.json",
       "{\"libraries\": [{\"name\": \"net.neoforged.fancymodloader:loader:47.1.0\"}],"
       "\"arguments\": {\"game\": [\"--fml.neoForgeVersion\", \"47.1.106\"]}}");

  put (instances, "Plain Pack/instance.json", "{\"name\": \"Plain Pack\", \"mcVersion\": \"1.20.1\"}");

  put (instances, "Quilt Pack/instance.json",
       "{\"id\": 5, \"name\": \"Quilt Pack\", \"mcVersion\": \"1.20.1\", \"modLoader\": \"quilt\"}");
  put (app, "bin/versions/quilt/quilt.json",
       "{\"libraries\": [{\"name\": \"org.quiltmc:quilt-loader:0.26.0-beta.1\"}]}");

  put (instances, "Zebra Pack/instance.json",
       "{\"id\": 7, \"name\": \"Zebra\", \"mcVersion\": \"1.7.10\", \"description\": \"zebras\","
       "\"authors\": [\"Alice\", \"Bob\"], \"modLoader\": \"zebra\"}");
  put (instances, "Zebra Pack/folder.jpg", "jpeg bytes");
  put (app, "bin/versions/zebra/zebra.json",
       "{\"libraries\": [{\"name\": \"net.minecraftforge:minecraftforge:1.7.10-10.13.4.1614-1.7.10\"}]}");

  put (instances, "incomplete/instance.json",
       "{\"name\": \"Incomplete\", \"mcVersion\": \"1.20.1\", \"installComplete\": false}");
  put (instances, "nameless/instance.json", "{\"mcVersion\": \"1.20.1\"}");
  put (instances, "badversion/instance.json", "{\"name\": \"Bad Version\", \"mcVersion\": \"not/valid\"}");
  put (instances, "stray.txt", "not a directory");
#ifndef G_OS_WIN32
  g_autofree gchar *link_path = g_build_filename (instances, "link", NULL);
  g_autoptr (GFile) link = g_file_new_for_path (link_path);
  g_assert_true (g_file_make_symbolic_link (link, "Zebra Pack", NULL, &error));
  g_assert_no_error (error);
#endif

  g_autoptr (GPtrArray) rows = mesh_ftba_model_scan (app);
  g_assert_cmpuint (rows->len, ==, 6);

  const MeshContentProjectInfo *beta = mesh_content_project_info (rows->pdata[0]);
  g_assert_cmpstr (beta->id, ==, "beta");
  g_assert_cmpstr (beta->name, ==, "beta pack");
  g_assert_cmpstr (beta->authors, ==, "");
  g_assert_cmpstr (beta->description, ==, C_ ("FTBApp", "Description is missing in the FTB App instance."));
  const MeshFtbAppPack *beta_pack = pack_of (rows->pdata[0]);
  g_assert_cmpstr (beta_pack->minecraft, ==, "1.20.1");
  g_assert_cmpstr (beta_pack->loader_uid, ==, "net.fabricmc.fabric-loader");
  g_assert_cmpstr (beta_pack->loader_version, ==, "0.16.0");
  g_assert_null (beta_pack->icon_file);
  g_assert_nonnull (beta_pack->icon_bytes);
  g_assert_cmpuint (g_bytes_get_size (beta_pack->icon_bytes), ==, 7);
  g_assert_cmpmem (g_bytes_get_data (beta_pack->icon_bytes, NULL), 7, "PNGDATA", 7);

  const MeshContentProjectInfo *delta = mesh_content_project_info (rows->pdata[1]);
  g_assert_cmpstr (delta->id, ==, "21");
  g_assert_cmpstr (delta->authors, ==, "Solo");
  const MeshFtbAppPack *delta_pack = pack_of (rows->pdata[1]);
  g_assert_cmpstr (delta_pack->loader_uid, ==, "net.minecraftforge");
  g_assert_cmpstr (delta_pack->loader_version, ==, "47.2.0");

  const MeshContentProjectInfo *gamma = mesh_content_project_info (rows->pdata[2]);
  g_assert_cmpstr (gamma->description, ==, "gamma desc");
  const MeshFtbAppPack *gamma_pack = pack_of (rows->pdata[2]);
  g_assert_cmpstr (gamma_pack->loader_uid, ==, "net.neoforged");
  g_assert_cmpstr (gamma_pack->loader_version, ==, "47.1.106");

  const MeshFtbAppPack *plain_pack = pack_of (rows->pdata[3]);
  g_assert_cmpstr (plain_pack->id, ==, "Plain Pack");
  g_assert_null (plain_pack->loader_uid);
  g_assert_null (plain_pack->loader_version);

  const MeshFtbAppPack *quilt_pack = pack_of (rows->pdata[4]);
  g_assert_cmpstr (quilt_pack->loader_uid, ==, "org.quiltmc.quilt-loader");
  g_assert_cmpstr (quilt_pack->loader_version, ==, "0.26.0-beta.1");

  const MeshContentProjectInfo *zebra = mesh_content_project_info (rows->pdata[5]);
  g_assert_cmpstr (zebra->id, ==, "7");
  g_assert_cmpstr (zebra->name, ==, "Zebra");
  g_assert_cmpstr (zebra->authors, ==, "Alice, Bob");
  g_assert_cmpstr (zebra->description, ==, "zebras");
  const MeshFtbAppPack *zebra_pack = pack_of (rows->pdata[5]);
  g_assert_cmpstr (zebra_pack->minecraft, ==, "1.7.10");
  g_assert_cmpstr (zebra_pack->loader_uid, ==, "net.minecraftforge");
  g_assert_cmpstr (zebra_pack->loader_version, ==, "10.13.4.1614");
  g_assert_nonnull (zebra_pack->icon_file);
  g_assert_true (g_str_has_suffix (zebra_pack->icon_file, "folder.jpg"));
  g_autofree gchar *zebra_directory = g_build_filename (instances, "Zebra Pack", NULL);
  g_assert_cmpstr (zebra_pack->directory, ==, zebra_directory);
  g_assert_null (zebra_pack->icon_bytes);

  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

static void
roots (void)
{
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-ftba-roots-XXXXXX", &error);
  g_assert_no_error (error);
  static const gchar record[] = "{\"name\": \"Only\", \"mcVersion\": \"1.20.1\"}";

  /* The bin/settings.json location is used when storage/settings.json is absent. */
  g_autofree gchar *fallback = g_build_filename (root, "fallback", NULL);
  put (fallback, "bin/settings.json", "{\"instanceLocation\": \"packs\"}");
  put (fallback, "packs/only/instance.json", record);
  g_autoptr (GPtrArray) from_bin = mesh_ftba_model_scan (fallback);
  g_assert_cmpuint (from_bin->len, ==, 1);
  g_assert_cmpstr (mesh_content_project_info (from_bin->pdata[0])->name, ==, "Only");

  /* Without any settings file no instances can be located. */
  g_autofree gchar *empty = g_build_filename (root, "empty", NULL);
  put (empty, "packs/only/instance.json", record);
  g_autoptr (GPtrArray) without_settings = mesh_ftba_model_scan (empty);
  g_assert_cmpuint (without_settings->len, ==, 0);

  /* A corrupted settings file behaves like a missing one. */
  g_autofree gchar *broken = g_build_filename (root, "broken", NULL);
  put (broken, "storage/settings.json", "{not json");
  put (broken, "packs/only/instance.json", record);
  g_autoptr (GPtrArray) unreadable = mesh_ftba_model_scan (broken);
  g_assert_cmpuint (unreadable->len, ==, 0);

  /* Absolute instance locations are honoured as-is. */
  g_autofree gchar *absolute = g_build_filename (root, "absolute", NULL);
  g_autofree gchar *elsewhere = g_build_filename (root, "elsewhere", NULL);
  g_autofree gchar *location = g_strdup_printf ("{\"instanceLocation\": \"%s\"}", elsewhere);
  put (absolute, "storage/settings.json", location);
  put (elsewhere, "only/instance.json", record);
  g_autoptr (GPtrArray) absolute_rows = mesh_ftba_model_scan (absolute);
  g_assert_cmpuint (absolute_rows->len, ==, 1);
  g_assert_cmpstr (mesh_content_project_info (absolute_rows->pdata[0])->name, ==, "Only");

  g_assert_nonnull (mesh_ftba_model_scan (NULL));

  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add_func ("/ftba/scan", scan);
  g_test_add_func ("/ftba/settings-roots", roots);
  return g_test_run ();
}
