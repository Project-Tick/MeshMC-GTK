#include <string.h>

#include "mesh-file-system.h"
#include "mesh-translations-model.h"

static void
bundled_catalogs (void)
{
  const gchar *directory = g_getenv ("MESH_TEST_LOCALE_DIR");
  g_autoptr (GError) error = NULL;
  g_autoptr (GDir) files = g_dir_open (directory, 0, &error);
  g_assert_no_error (error);
  const gchar *filename;
  guint count = 0;
  while ((filename = g_dir_read_name (files)))
    {
      if (!g_str_has_suffix (filename, ".po"))
        continue;
      g_autofree gchar *path = g_build_filename (directory, filename, NULL);
      g_autoptr (MeshPoCatalog) catalog = mesh_po_catalog_read (path, &error);
      if (error)
        g_test_message ("%s: %s", filename, error->message);
      g_assert_no_error (error);
      g_assert_nonnull (catalog);
      ++count;
    }
  g_assert_cmpuint (count, >, 40);
}

static void
plural (void)
{
  const gchar *text =
      "msgid \"\"\nmsgstr \"\"\n"
      "\"Plural-Forms: nplurals=3; plural=(n==1 ? 0 : n%10==2 ? 1 : 2);\\n\"\n\n"
      "msgctxt \"Test|\"\nmsgid \"apple\"\nmsgid_plural \"apples\"\n"
      "msgstr[0] \"one\"\nmsgstr[1] \"two\"\nmsgstr[2] \"many\"\n\n"
      "msgctxt \"Test|\"\nmsgid \"text %1 %2\"\nmsgstr \"%2 + %1 %n %s\"\n\n"
      "#, fuzzy\nmsgid \"fuzzy\"\nmsgstr \"unverified\"\n";
  g_autoptr (GBytes) bytes = g_bytes_new_static (text, strlen (text));
  g_autoptr (GError) error = NULL;
  g_autoptr (MeshPoCatalog) catalog = mesh_po_catalog_parse (bytes, &error);
  g_assert_no_error (error);
  g_assert_cmpstr (mesh_po_catalog_get_plural (catalog, "Test", "apple", "apples", 1), ==, "one");
  g_assert_cmpstr (mesh_po_catalog_get_plural (catalog, "Test", "apple", "apples", 12), ==, "two");
  g_assert_cmpstr (mesh_po_catalog_get_plural (catalog, "Test", "apple", "apples", 5), ==, "many");
  g_assert_cmpstr (mesh_po_catalog_get (catalog, NULL, "fuzzy"), ==, "fuzzy");
  MeshPoStatistics stats = mesh_po_catalog_statistics (catalog);
  g_assert_cmpuint (stats.translated, ==, 2);
  g_assert_cmpuint (stats.fuzzy, ==, 1);
  mesh_translation_set_active (catalog);
  g_autofree gchar *message = mesh_tr_format ("Test", "text %1 %2", (const gchar *const[]){ "A", "B", NULL });
  g_assert_cmpstr (message, ==, "B + A %n %s");
  mesh_translation_set_active (NULL);
}

static void
selection (void)
{
  g_autoptr (GError) error = NULL;
  g_autofree gchar *directory = g_dir_make_tmp ("meshmc-translation-XXXXXX", &error);
  g_assert_no_error (error);
  g_autofree gchar *bundled = g_build_filename (directory, "bundled", NULL);
  g_assert_cmpint (g_mkdir_with_parents (bundled, 0700), ==, 0);
  g_autofree gchar *bundled_turkish = g_build_filename (bundled, "tr.po", NULL);
  g_assert_true (g_file_set_contents (bundled_turkish,
                                    "msgctxt \"AboutDialog\"\nmsgid \"Close\"\nmsgstr \"Kapat\"\n\n"
                                    "msgid \"Open\"\nmsgstr \"\"\n", -1, &error));
  g_assert_no_error (error);
  g_autoptr (MeshSettings) settings = mesh_settings_new ();
  mesh_settings_register_key (settings, "Language", g_variant_new_string ("tr"));
  g_autoptr (MeshTranslationsModel) model =
      mesh_translations_model_new (directory, bundled, settings, &error);
  g_assert_no_error (error);
  g_assert_cmpstr (mesh_translations_selected (model), ==, "tr");
  g_assert_cmpint (mesh_translations_selected_index (model), >=, 0);
  g_autoptr (MeshLanguage) language = mesh_translations_find (model, "tr");
  g_assert_nonnull (language);
  g_assert_true (mesh_language_available (language));
  g_assert_cmpstr (mesh_language_name (language), ==, "Türkçe");
  g_assert_cmpfloat (mesh_language_completeness (language), >, 0.0);
  g_assert_cmpfloat (mesh_language_completeness (language), <, 100.0);
  g_assert_cmpstr (mesh_tr_context ("AboutDialog", "Close"), ==, "Kapat");

  g_autofree gchar *path = g_build_filename (directory, "tr.po", NULL);
  g_assert_true (g_file_set_contents (path, "msgid \"Close\"\nmsgstr \"Kapat (yerel)\"\n", -1, &error));
  g_assert_no_error (error);
  g_assert_true (mesh_translations_reload (model, &error));
  g_assert_no_error (error);
  g_assert_cmpstr (mesh_tr ("Close"), ==, "Kapat (yerel)");
  g_assert_true (mesh_translations_select (model, "tr-TR", &error));
  g_assert_no_error (error);
  g_assert_cmpstr (mesh_translations_selected (model), ==, "tr");
  g_assert_true (mesh_translations_select (model, "en-US", &error));
  g_assert_no_error (error);
  g_assert_cmpstr (mesh_tr ("Close"), ==, "Close");
  g_autoptr (GVariant) saved = mesh_settings_get (settings, "Language");
  g_assert_cmpstr (g_variant_get_string (saved, NULL), ==, "en_US");
  g_clear_object (&model);
  g_assert_true (mesh_fs_remove (directory, &error));
  g_assert_no_error (error);
}

gint
main (gint argc, gchar **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add_func ("/translations/bundled-catalogs", bundled_catalogs);
  g_test_add_func ("/translations/plural", plural);
  g_test_add_func ("/translations/selection", selection);
  return g_test_run ();
}
