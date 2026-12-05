#include "mesh-file-system.h"
#include "mesh-json.h"
#include "mesh-theme.h"

gboolean
mesh_theme_parse_color (const gchar *text, GdkRGBA *color)
{
  if (!text || !*text)
    return FALSE;
  if (strlen (text) == 9 && *text == '#' && strspn (text + 1, "0123456789abcdefABCDEF") == 8)
    {
      g_autofree gchar *value = g_strdup_printf ("#%.6s%.2s", text + 3, text + 1);
      return gdk_rgba_parse (color, value);
    }
  return gdk_rgba_parse (color, text);
}

void
mesh_theme_entry_free (MeshThemeEntry *entry)
{
  if (!entry)
    return;
  g_free (entry->id);
  g_free (entry->folder);
  g_free (entry->title);
  g_free (entry->details);
  g_free (entry->error);
  g_free (entry->stylesheet);
  mesh_theme_data_free (entry->data);
  g_free (entry);
}

static void
set_problem (MeshThemeEntry *entry, const gchar *message)
{
  g_set_str (&entry->error, message);
  g_set_str (&entry->details, message);
}

static gboolean
old_default (MeshThemeEntry *entry, const gchar *style)
{
  if (!g_str_equal (entry->id, "custom") || entry->data->set_colors != (1u << MESH_THEME_COLOR_COUNT) - 1)
    return FALSE;
  GdkRGBA expected[MESH_THEME_COLOR_COUNT];
  mesh_theme_default_colors (TRUE, expected);
  gdk_rgba_parse (&expected[MESH_THEME_TOOLTIP_BASE], "#ffffff");
  for (guint i = 0; i < MESH_THEME_COLOR_COUNT; ++i)
    if (!gdk_rgba_equal (&expected[i], &entry->data->colors[i]))
      return FALSE;
  const gchar *known = "QToolTip { color: #ffffff; background-color: #2a82da; border: 1px solid white; }";
  return !*style || g_str_equal (style, known);
}

static const gchar *
string_member (JsonObject *object, const gchar *key)
{
  return object ? mesh_json_require_string (json_object_get_member (object, key), key, NULL) : NULL;
}

MeshThemeEntry *
mesh_custom_theme_load (const gchar *folder)
{
  MeshThemeEntry *entry = g_new0 (MeshThemeEntry, 1);
  entry->id = g_path_get_basename (folder);
  entry->folder = g_strdup (folder);
  entry->title = g_strdup (entry->id);
  g_autofree gchar *source = g_build_filename (folder, "theme.json", NULL);
  g_autoptr (GFile) file = g_file_new_for_path (source);
  g_autoptr (GError) error = NULL;
  g_autoptr (GBytes) raw = mesh_fs_read_limited (file, 4 * 1024 * 1024, NULL, &error);
  g_autoptr (JsonNode) document = raw ? mesh_json_parse (raw, TRUE, &error) : NULL;
  JsonObject *object = document ? mesh_json_require_object (document, "Theme JSON file", &error) : NULL;
  if (!object)
    {
      set_problem (entry, error ? error->message : "Invalid theme.json");
      return entry;
    }
  const gchar *name = string_member (object, "name");
  if (name && *name)
    g_set_str (&entry->title, name);
  entry->data = mesh_theme_data_new (entry->title);
  JsonObject *colors = mesh_json_require_object (json_object_get_member (object, "colors"), "colors", NULL);
  for (guint i = 0; i < MESH_THEME_COLOR_COUNT; ++i)
    if (mesh_theme_parse_color (string_member (colors, mesh_theme_color_key (i)), &entry->data->colors[i]))
      entry->data->set_colors |= 1u << i;
  JsonObject *logs = mesh_json_require_object (json_object_get_member (object, "logColors"), "logColors", NULL);
  const gchar *const *levels = mesh_theme_log_levels ();
  for (guint i = 0; levels[i]; ++i)
    {
      GdkRGBA color;
      if (mesh_theme_parse_color (string_member (logs, levels[i]), &color))
        g_hash_table_insert (entry->data->logs, g_strdup (levels[i]), gdk_rgba_copy (&color));
    }
  const gchar *css = string_member (object, "gtkCssFilePath");
  gboolean gtk_css = css && *css;
  if (!gtk_css)
    css = string_member (object, "qssFilePath");
  g_autofree gchar *default_css = g_build_filename (folder, "gtk.css", NULL);
  if (!css || !*css)
    css = g_file_test (default_css, G_FILE_TEST_IS_REGULAR) ? "gtk.css" : "themeStyle.css";
  g_autofree gchar *path = g_path_is_absolute (css) ? NULL : mesh_fs_path_inside (folder, css);
  if (!path || g_str_equal (path, folder) || g_file_test (path, G_FILE_TEST_IS_SYMLINK))
    {
      g_autofree gchar *reason = mesh_tr_format ("QObject|", "Its stylesheet (%1) is outside of its folder.", (const gchar *[]) { css, NULL });
      set_problem (entry, reason);
      return entry;
    }
  g_autofree gchar *style = g_strdup ("");
  if (g_file_test (path, G_FILE_TEST_IS_REGULAR))
    {
      g_autoptr (GFile) sheet = g_file_new_for_path (path);
      g_autoptr (GBytes) bytes = mesh_fs_read_limited (sheet, 4 * 1024 * 1024, NULL, &error);
      if (!bytes)
        {
          set_problem (entry, error->message);
          return entry;
        }
      gsize length;
      const gchar *data = g_bytes_get_data (bytes, &length);
      g_free (style);
      style = data ? g_strndup (data, length) : g_strdup ("");
      g_strstrip (style);
      entry->stylesheet = g_strdup (path);
      entry->qt_stylesheet = !gtk_css && !g_str_equal (css, "gtk.css");
    }
  if (old_default (entry, style))
    {
      mesh_theme_entry_free (entry);
      return NULL;
    }
  entry->details = mesh_theme_reuse_summary (source);
  if (!*entry->details)
    {
      g_free (entry->details);
      entry->details = mesh_tr_format ("ThemeList|", "In the themes folder, \"%1\"", (const gchar *[]) { entry->id, NULL });
    }
  return entry;
}
