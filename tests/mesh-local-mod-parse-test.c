#include "mesh-file-system.h"
#include "mesh-local-mod-parse-task.h"
#include "mesh-mod.h"
#include "mesh-zip.h"

static gchar *
write_mod (const gchar *root, const gchar *name, const MeshZipEntry *entries, guint count)
{
  g_autoptr (GError) error = NULL;
  g_autofree gchar *path = g_build_filename (root, name, NULL);
  g_assert_true (mesh_zip_write (path, entries, count, NULL, NULL, NULL, &error));
  g_assert_no_error (error);
  for (guint i = 0; i < count; i++)
    g_bytes_unref (entries[i].contents);
  return g_steal_pointer (&path);
}

static void
put (const gchar *root, const gchar *relative, const gchar *text)
{
  g_autofree gchar *path = g_build_filename (root, relative, NULL);
  g_autoptr (GBytes) bytes = g_bytes_new (text, strlen (text));
  g_autoptr (GError) error = NULL;
  g_assert_true (mesh_fs_write (path, bytes, &error));
  g_assert_no_error (error);
}

static MeshZipEntry
text_entry (const gchar *name, const gchar *text)
{
  return (MeshZipEntry){ .name = name, .contents = g_bytes_new_static (text, strlen (text)) };
}

static void
forge_toml (void)
{
  static const gchar toml[] = "modLoader = \"javafml\"\n"
                              "loaderVersion = \"[47,)\"\n"
                              "credits = \"Root credits\"\n"
                              "\n"
                              "[[mods]]\n"
                              "modId = \"demo\"\n"
                              "displayName = \"Demo Mod\"\n"
                              "version = \"3.1\"\n"
                              "description = \"A demo\"\n"
                              "credits = \"Mod credits\"\n"
                              "displayURL = \"no-scheme.example\"\n"
                              "authors = \"Sam\"\n";
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-mod-toml-XXXXXX", &error);
  g_assert_no_error (error);
  const MeshZipEntry entries[] = { text_entry ("META-INF/mods.toml", toml) };
  g_autofree gchar *path = write_mod (root, "demo.jar", entries, G_N_ELEMENTS (entries));
  g_autoptr (MeshModDetails) details = mesh_mod_parse_local (path, MESH_MOD_ZIP);
  g_assert_nonnull (details);
  g_assert_cmpstr (details->id, ==, "demo");
  g_assert_cmpstr (details->name, ==, "Demo Mod");
  g_assert_cmpstr (details->version, ==, "3.1");
  g_assert_cmpstr (details->description, ==, "A demo");
  g_assert_cmpstr (details->credits, ==, "Root credits");
  g_assert_cmpstr (details->homepage, ==, "http://no-scheme.example");
  g_assert_cmpuint (g_strv_length (details->authors), ==, 1);
  g_assert_cmpstr (details->authors[0], ==, "Sam");
  g_assert_null (details->minecraft_version);
  g_assert_null (details->update_url);
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

static void
jar_version (void)
{
  static const gchar toml[] = "[[mods]]\nmodId = \"sub\"\ndisplayName = \"Sub\"\nversion = \"${file.jarVersion}\"\n";
  static const gchar *const manifests[] = {
    "Manifest-Version: 1.0\nImplementation-Version: 8.4\n\n",
    "Implementation-Version: unspecified task ':jar' property 'archiveVersion' value\n",
    "Manifest-Version: 1.0\nBuilt-By: nobody\n",
  };
  const gchar *const expected[] = { "8.4", "NONE", "NONE" };
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-mod-jarversion-XXXXXX", &error);
  g_assert_no_error (error);
  for (guint i = 0; i < G_N_ELEMENTS (manifests); ++i)
    {
      g_autofree gchar *name = g_strdup_printf ("sub-%u.jar", i);
      const MeshZipEntry entries[] = {
        text_entry ("META-INF/mods.toml", toml),
        text_entry ("META-INF/MANIFEST.MF", manifests[i]),
      };
      g_autofree gchar *path = write_mod (root, name, entries, G_N_ELEMENTS (entries));
      g_autoptr (MeshModDetails) details = mesh_mod_parse_local (path, MESH_MOD_ZIP);
      g_assert_nonnull (details);
      g_assert_cmpstr (details->version, ==, expected[i]);
    }
  /* Without any manifest the placeholder still resolves to NONE. */
  const MeshZipEntry entries[] = { text_entry ("META-INF/mods.toml", toml) };
  g_autofree gchar *path = write_mod (root, "sub-none.jar", entries, G_N_ELEMENTS (entries));
  g_autoptr (MeshModDetails) details = mesh_mod_parse_local (path, MESH_MOD_ZIP);
  g_assert_nonnull (details);
  g_assert_cmpstr (details->version, ==, "NONE");
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

static void
mcmod_info (void)
{
  static const gchar *const documents[] = {
    ("[{\"modid\": \"legacy\", \"name\": \"Legacy\", \"version\": \"1.0\", \"description\": \"desc\","
     "\"credits\": \"cr\", \"url\": \"host.example/path\", \"updateUrl\": \"update.example\", \"authorList\": [\"A\", \"B\"]}]"),
    "{\"modinfoversion\": 2, \"modlist\": [{\"modid\": \"m2\", \"name\": \"N2\", \"version\": \"2\"}]}",
    "{\"modListVersion\": 2, \"modList\": [{\"modid\": \"m3\", \"name\": \"N3\", \"version\": \"3\"}]}",
    "[{\"modid\": \"ex\", \"name\": \"Example Mod\", \"version\": \"1\"}]",
    "[{\"modid\": \"au\", \"name\": \"Authors\", \"version\": \"1\", \"authorList\": [], \"authors\": [\"C\"]}]",
  };
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-mod-mcmod-XXXXXX", &error);
  g_assert_no_error (error);
  for (guint i = 0; i < G_N_ELEMENTS (documents); ++i)
    {
      g_autofree gchar *name = g_strdup_printf ("legacy-%u.jar", i);
      const MeshZipEntry entries[] = { text_entry ("mcmod.info", documents[i]) };
      g_autofree gchar *path = write_mod (root, name, entries, G_N_ELEMENTS (entries));
      g_autoptr (MeshModDetails) details = mesh_mod_parse_local (path, MESH_MOD_ZIP);
      g_assert_nonnull (details);
      switch (i)
        {
        case 0:
          g_assert_cmpstr (details->id, ==, "legacy");
          g_assert_cmpstr (details->name, ==, "Legacy");
          g_assert_cmpstr (details->version, ==, "1.0");
          g_assert_cmpstr (details->description, ==, "desc");
          g_assert_cmpstr (details->credits, ==, "cr");
          g_assert_cmpstr (details->homepage, ==, "http://host.example/path");
          g_assert_cmpstr (details->update_url, ==, "update.example");
          g_assert_cmpuint (g_strv_length (details->authors), ==, 2);
          g_assert_cmpstr (details->authors[0], ==, "A");
          g_assert_cmpstr (details->authors[1], ==, "B");
          break;
        case 1:
          g_assert_cmpstr (details->id, ==, "m2");
          g_assert_cmpstr (details->version, ==, "2");
          break;
        case 2:
          g_assert_cmpstr (details->id, ==, "m3");
          g_assert_cmpstr (details->version, ==, "3");
          break;
        case 3:
          g_assert_cmpstr (details->id, ==, "ex");
          g_assert_null (details->name);
          break;
        default:
          g_assert_cmpuint (g_strv_length (details->authors), ==, 1);
          g_assert_cmpstr (details->authors[0], ==, "C");
          break;
        }
    }
  const gchar *const rejected[] = {
    "[]",
    "{not json",
    "{\"modinfoversion\": 3, \"modlist\": []}",
  };
  for (guint i = 0; i < G_N_ELEMENTS (rejected); ++i)
    {
      g_autofree gchar *name = g_strdup_printf ("legacy-rejected-%u.jar", i);
      const MeshZipEntry entries[] = { text_entry ("mcmod.info", rejected[i]) };
      g_autofree gchar *path = write_mod (root, name, entries, G_N_ELEMENTS (entries));
      g_autoptr (MeshModDetails) details = mesh_mod_parse_local (path, MESH_MOD_ZIP);
      g_assert_null (details);
    }
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

static void
fabric_metadata (void)
{
  static const gchar json[] = "{\"schemaVersion\": 1, \"id\": \"fab\", \"name\": \"Fabric Mod\", \"version\": \"0.2.0\","
                              "\"description\": \"fabric desc\", \"contact\": {\"homepage\": \"https://fab.example\"},"
                              "\"authors\": [\"X\", {\"name\": \"Y\"}, 5, {\"ignored\": 1}]}";
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-mod-fabric-XXXXXX", &error);
  g_assert_no_error (error);
  const MeshZipEntry entries[] = { text_entry ("fabric.mod.json", json) };
  g_autofree gchar *path = write_mod (root, "fabric.jar", entries, G_N_ELEMENTS (entries));
  g_autoptr (MeshModDetails) details = mesh_mod_parse_local (path, MESH_MOD_ZIP);
  g_assert_nonnull (details);
  g_assert_cmpstr (details->id, ==, "fab");
  g_assert_cmpstr (details->name, ==, "Fabric Mod");
  g_assert_cmpstr (details->version, ==, "0.2.0");
  g_assert_cmpstr (details->description, ==, "fabric desc");
  g_assert_cmpstr (details->homepage, ==, "https://fab.example");
  g_assert_cmpuint (g_strv_length (details->authors), ==, 2);
  g_assert_cmpstr (details->authors[0], ==, "X");
  g_assert_cmpstr (details->authors[1], ==, "Y");
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

static void
quilt_metadata (void)
{
  static const gchar contributors[] = "{\"quilt_loader\": {\"id\": \"q\", \"version\": \"0.3.0\","
                                      "\"metadata\": {\"name\": \"Quilt Mod\", \"description\": \"quilt desc\","
                                      "\"contact\": {\"homepage\": \"https://q.example\"},"
                                      "\"contributors\": {\"Alice\": \"Owner\", \"Bob\": \"Dev\"}}}}";
  static const gchar fallback[] = "{\"quilt_loader\": {\"id\": \"q2\", \"version\": \"1\", \"metadata\": {}},"
                                  "\"contact\": {\"homepage\": \"https://root.example\"}}";
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-mod-quilt-XXXXXX", &error);
  g_assert_no_error (error);
  const MeshZipEntry first[] = { text_entry ("quilt.mod.json", contributors) };
  g_autofree gchar *path = write_mod (root, "quilt.jar", first, G_N_ELEMENTS (first));
  g_autoptr (MeshModDetails) details = mesh_mod_parse_local (path, MESH_MOD_ZIP);
  g_assert_nonnull (details);
  g_assert_cmpstr (details->id, ==, "q");
  g_assert_cmpstr (details->name, ==, "Quilt Mod");
  g_assert_cmpstr (details->version, ==, "0.3.0");
  g_assert_cmpstr (details->description, ==, "quilt desc");
  g_assert_cmpstr (details->homepage, ==, "https://q.example");
  g_assert_cmpuint (g_strv_length (details->authors), ==, 2);
  g_assert_cmpstr (details->authors[0], ==, "Alice");
  g_assert_cmpstr (details->authors[1], ==, "Bob");

  const MeshZipEntry second[] = { text_entry ("quilt.mod.json", fallback) };
  g_autofree gchar *other = write_mod (root, "quilt-root.jar", second, G_N_ELEMENTS (second));
  g_autoptr (MeshModDetails) root_details = mesh_mod_parse_local (other, MESH_MOD_ZIP);
  g_assert_nonnull (root_details);
  g_assert_cmpstr (root_details->name, ==, "q2");
  g_assert_cmpstr (root_details->homepage, ==, "https://root.example");
  g_assert_null (root_details->authors);
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

static void
forge_properties (void)
{
  static const gchar complete[] = "forge.major.number=1\nforge.minor.number=2\nforge.revision.number=3\nforge.build.number=4\n";
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-mod-properties-XXXXXX", &error);
  g_assert_no_error (error);
  const MeshZipEntry full[] = { text_entry ("forgeversion.properties", complete) };
  g_autofree gchar *path = write_mod (root, "forge.jar", full, G_N_ELEMENTS (full));
  g_autoptr (MeshModDetails) details = mesh_mod_parse_local (path, MESH_MOD_ZIP);
  g_assert_nonnull (details);
  g_assert_cmpstr (details->id, ==, "Forge");
  g_assert_cmpstr (details->name, ==, "Minecraft Forge");
  g_assert_cmpstr (details->version, ==, "1.2.3.4");
  g_assert_cmpstr (details->homepage, ==, "http://www.minecraftforge.net/forum/");

  const MeshZipEntry empty[] = { text_entry ("forgeversion.properties", "") };
  g_autofree gchar *bare = write_mod (root, "forge-empty.jar", empty, G_N_ELEMENTS (empty));
  g_autoptr (MeshModDetails) missing = mesh_mod_parse_local (bare, MESH_MOD_ZIP);
  g_assert_nonnull (missing);
  g_assert_cmpstr (missing->version, ==, "0.0.0.0");
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

static void
litemod_metadata (void)
{
  static const gchar json[] = "{\"name\": \"Lite Mod\", \"version\": \"1.1\", \"revision\": \"rev1\", \"mcversion\": \"1.12.2\","
                              "\"description\": \"lite desc\", \"url\": \"lite.example\", \"author\": \"A\"}";
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-mod-litemod-XXXXXX", &error);
  g_assert_no_error (error);
  const MeshZipEntry entries[] = { text_entry ("litemod.json", json) };
  g_autofree gchar *path = write_mod (root, "lite.litemod", entries, G_N_ELEMENTS (entries));
  g_autoptr (MeshModDetails) details = mesh_mod_parse_local (path, MESH_MOD_LITEMOD);
  g_assert_nonnull (details);
  g_assert_cmpstr (details->id, ==, "Lite Mod");
  g_assert_cmpstr (details->name, ==, "Lite Mod");
  g_assert_cmpstr (details->version, ==, "1.1");
  g_assert_cmpstr (details->minecraft_version, ==, "1.12.2");
  g_assert_cmpstr (details->description, ==, "lite desc");
  g_assert_cmpstr (details->homepage, ==, "lite.example");
  g_assert_cmpuint (g_strv_length (details->authors), ==, 1);
  g_assert_cmpstr (details->authors[0], ==, "A");

  static const gchar revision_only[] = "{\"name\": \"Revision\", \"revision\": \"rev9\"}";
  const MeshZipEntry revision[] = { text_entry ("litemod.json", revision_only) };
  g_autofree gchar *other = write_mod (root, "revision.litemod", revision, G_N_ELEMENTS (revision));
  g_autoptr (MeshModDetails) fallback = mesh_mod_parse_local (other, MESH_MOD_LITEMOD);
  g_assert_nonnull (fallback);
  g_assert_cmpstr (fallback->version, ==, "rev9");
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

static void
directories (void)
{
  static const gchar json[] = "[{\"modid\": \"folder\", \"name\": \"Folder Mod\", \"version\": \"7\"}]";
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-mod-folder-XXXXXX", &error);
  g_assert_no_error (error);
  g_autofree gchar *folder = g_build_filename (root, "Extracted Mod", NULL);
  put (folder, "mcmod.info", json);
  g_autoptr (MeshModDetails) details = mesh_mod_parse_local (folder, MESH_MOD_DIRECTORY);
  g_assert_nonnull (details);
  g_assert_cmpstr (details->id, ==, "folder");
  g_assert_cmpstr (details->version, ==, "7");

  g_autofree gchar *empty = g_build_filename (root, "Empty Mod", NULL);
  g_assert_true (g_mkdir_with_parents (empty, 0777) == 0);
  g_assert_null (mesh_mod_parse_local (empty, MESH_MOD_DIRECTORY));
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

static void
unsupported_inputs (void)
{
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-mod-unsupported-XXXXXX", &error);
  g_assert_no_error (error);
  g_autofree gchar *path = g_build_filename (root, "plain.txt", NULL);
  g_assert_true (g_file_set_contents (path, "not an archive", -1, &error));
  g_assert_no_error (error);
  g_assert_null (mesh_mod_parse_local (path, MESH_MOD_FILE));

  const MeshZipEntry entries[] = { text_entry ("assets/logo.png", "png") };
  g_autofree gchar *archive = write_mod (root, "opaque.jar", entries, G_N_ELEMENTS (entries));
  g_assert_null (mesh_mod_parse_local (archive, MESH_MOD_ZIP));
  g_assert_null (mesh_mod_parse_local (archive, MESH_MOD_LITEMOD));
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

typedef struct
{
  GMainLoop *loop;
  MeshModDetails *details;
  GError *error;
} ParseResult;

static void
parsed (GObject *source, GAsyncResult *result, gpointer data)
{
  ParseResult *state = data;
  state->details = mesh_mod_parse_local_finish (MESH_MOD (source), result, &state->error);
  g_main_loop_quit (state->loop);
}

static void
async_parse (void)
{
  static const gchar toml[] = "[[mods]]\nmodId = \"async\"\ndisplayName = \"Async Mod\"\nversion = \"5.0\"\n";
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-mod-async-XXXXXX", &error);
  g_assert_no_error (error);
  const MeshZipEntry entries[] = { text_entry ("META-INF/mods.toml", toml) };
  g_autofree gchar *path = write_mod (root, "async.jar", entries, G_N_ELEMENTS (entries));
  g_autoptr (MeshMod) mod = mesh_mod_open (path, &error);
  g_assert_no_error (error);
  g_assert_nonnull (mod);
  g_assert_cmpint (mesh_mod_kind (mod), ==, MESH_MOD_ZIP);
  g_autoptr (GMainLoop) loop = g_main_loop_new (NULL, FALSE);
  ParseResult state = { .loop = loop };
  mesh_mod_parse_local_async (mod, NULL, parsed, &state);
  g_main_loop_run (loop);
  g_assert_no_error (state.error);
  g_assert_nonnull (state.details);
  g_assert_cmpstr (state.details->id, ==, "async");
  g_assert_cmpstr (state.details->version, ==, "5.0");
  mesh_mod_details_free (state.details);
  g_clear_error (&state.error);
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add_func ("/mod-metadata/forge-toml", forge_toml);
  g_test_add_func ("/mod-metadata/jar-version", jar_version);
  g_test_add_func ("/mod-metadata/mcmod-info", mcmod_info);
  g_test_add_func ("/mod-metadata/fabric", fabric_metadata);
  g_test_add_func ("/mod-metadata/quilt", quilt_metadata);
  g_test_add_func ("/mod-metadata/forge-properties", forge_properties);
  g_test_add_func ("/mod-metadata/litemod", litemod_metadata);
  g_test_add_func ("/mod-metadata/directory", directories);
  g_test_add_func ("/mod-metadata/unsupported-inputs", unsupported_inputs);
  g_test_add_func ("/mod-metadata/async", async_parse);
  return g_test_run ();
}
