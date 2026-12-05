#include "mesh-file-system.h"
#include "mesh-json.h"
#include "mesh-theme.h"

static GdkRGBA
rgba (const gchar *text)
{
  GdkRGBA color;
  g_assert_true (gdk_rgba_parse (&color, text));
  return color;
}

static MeshColor
mesh_color (GdkRGBA c)
{
  return (MeshColor){ c.red, c.green, c.blue, c.alpha };
}

static void
quick_colors (void)
{
  const gchar *cases[][3] = {
    { "#2b1f3a", "#f0e8ff", "#b070ff" },
    { "#f3f3f3", "#1a1a1a", "#0078d4" },
    { "#808080", "#7f7f7f", "#ffff00" },
  };
  for (guint i = 0; i < G_N_ELEMENTS (cases); ++i)
    {
      g_autoptr (MeshThemeData) theme = mesh_theme_data_new ("Quick");
      GdkRGBA back = rgba (cases[i][0]), text = rgba (cases[i][1]), accent = rgba (cases[i][2]);
      mesh_theme_quick_colors (theme, &back, &text, &accent);
      g_assert_cmpuint (theme->set_colors, ==, (1u << MESH_THEME_COLOR_COUNT) - 1);
      GdkRGBA *c = theme->colors;
      g_assert_true (gdk_rgba_equal (&c[MESH_THEME_WINDOW], &back));
      g_assert_true (gdk_rgba_equal (&c[MESH_THEME_HIGHLIGHT], &accent));
      g_assert_cmpfloat (mesh_color_contrast_ratio (mesh_color (c[MESH_THEME_WINDOW_TEXT]), mesh_color (back)), >=, 4.499);
      g_assert_cmpfloat (mesh_color_contrast_ratio (mesh_color (c[MESH_THEME_TEXT]), mesh_color (c[MESH_THEME_BASE])), >=, 4.499);
      g_assert_cmpfloat (mesh_color_contrast_ratio (mesh_color (c[MESH_THEME_BUTTON_TEXT]), mesh_color (c[MESH_THEME_BUTTON])), >=, 4.499);
      g_assert_cmpfloat (mesh_color_contrast_ratio (mesh_color (c[MESH_THEME_LINK]), mesh_color (c[MESH_THEME_BASE])), >=, 4.499);
      g_assert_cmpint (mesh_color_is_dark (mesh_color (c[MESH_THEME_BASE])), ==, mesh_color_is_dark (mesh_color (back)));
      g_assert_false (gdk_rgba_equal (&c[MESH_THEME_BASE], &back));
    }
}

static void
save_and_copy (void)
{
  g_autoptr (GError) error = NULL;
  g_autofree gchar *directory = g_dir_make_tmp ("mesh-theme-writer-XXXXXX", &error);
  g_assert_no_error (error);
  g_autofree gchar *themes = g_build_filename (directory, "themes", NULL);
  g_autofree gchar *source = g_build_filename (themes, "Original", NULL);
  g_autofree gchar *resources = g_build_filename (source, "resources", NULL);
  g_autofree gchar *original = g_build_filename (source, "theme.json", NULL);
  g_autofree gchar *stylesheet = g_build_filename (source, "style.qss", NULL);
  g_autofree gchar *image = g_build_filename (resources, "image.svg", NULL);
  g_assert_true (mesh_fs_ensure_directory (resources, &error));
  g_assert_true (g_file_set_contents (original,
    "{\"name\":\"Original\",\"widgets\":\"Fusion\",\"qssFilePath\":\"style.qss\",\"future\":1,"
    "\"colors\":{\"Window\":\"#000000\",\"fadeAmount\":0.5},\"logColors\":{\"Debug\":\"#00ff00\"}}", -1, &error));
  g_assert_true (g_file_set_contents (stylesheet, "QToolTip { color: red; }", -1, &error));
  g_assert_true (g_file_set_contents (image, "<svg/>", -1, &error));

  GdkRGBA back = rgba ("#2b1f3a"), text = rgba ("#f0e8ff"), accent = rgba ("#b070ff"), red = rgba ("#ff6060");
  g_autoptr (MeshThemeData) theme = mesh_theme_data_new ("Purple");
  mesh_theme_quick_colors (theme, &back, &text, &accent);
  g_hash_table_insert (theme->logs, g_strdup ("Error"), gdk_rgba_copy (&red));
  g_assert_true (mesh_theme_write (themes, "New", theme, NULL, &error));
  g_assert_true (mesh_theme_write (themes, "Purple", theme, source, &error));
  g_assert_true (mesh_theme_write (themes, "Purple", theme, NULL, &error));
  g_assert_no_error (error);

  g_autofree gchar *copied = g_build_filename (themes, "Purple", NULL);
  g_autofree gchar *copied_image = g_build_filename (copied, "resources", "image.svg", NULL);
  g_autofree gchar *copied_json = g_build_filename (copied, "theme.json", NULL);
  g_assert_true (g_file_test (copied_image, G_FILE_TEST_IS_REGULAR));
  g_autoptr (MeshThemeEntry) entry = mesh_custom_theme_load (copied);
  g_assert_null (entry->error);
  g_assert_true (entry->qt_stylesheet);
  g_assert_cmpstr (entry->title, ==, "Purple");
  g_assert_true (gdk_rgba_equal (&entry->data->colors[MESH_THEME_WINDOW], &back));
  g_assert_true (gdk_rgba_equal (g_hash_table_lookup (entry->data->logs, "Error"), &red));
  g_assert_cmpuint (g_hash_table_size (entry->data->logs), ==, 1);
  g_autoptr (JsonNode) node = mesh_json_read (copied_json, TRUE, &error);
  g_assert_no_error (error);
  JsonObject *json = json_node_get_object (node);
  g_assert_cmpint (json_object_get_int_member (json, "future"), ==, 1);
  g_assert_false (json_object_has_member (json, "widgets"));
  g_assert_false (json_object_has_member (json_object_get_object_member (json, "colors"), "fadeAmount"));
  g_autoptr (MeshThemeEntry) unchanged = mesh_custom_theme_load (source);
  GdkRGBA black = rgba ("#000000");
  g_assert_true (gdk_rgba_equal (&unchanged->data->colors[MESH_THEME_WINDOW], &black));

  const gchar *names[] = { "Purple", "Green", "Dark", "a/b", ".." };
  const gchar *expected[] = { "Purple 2", "Green", "Dark 2", "a-b", "theme" };
  for (guint i = 0; i < G_N_ELEMENTS (names); ++i)
    {
      g_autofree gchar *id = mesh_theme_free_id (themes, names[i], (const gchar *[]){ "dark", NULL });
      g_assert_cmpstr (id, ==, expected[i]);
    }
  g_autoptr (GDir) parent = g_dir_open (directory, 0, &error);
  const gchar *name;
  while ((name = g_dir_read_name (parent)))
    g_assert_false (g_str_has_prefix (name, ".theme-new-"));
  g_assert_true (mesh_fs_remove (directory, NULL));
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add_func ("/theme-writer/quick-colors", quick_colors);
  g_test_add_func ("/theme-writer/save-and-copy", save_and_copy);
  return g_test_run ();
}
