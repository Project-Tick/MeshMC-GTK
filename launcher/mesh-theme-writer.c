#include <errno.h>

#include "mesh-file-system.h"
#include "mesh-json.h"
#include "mesh-theme.h"

static const gchar *const keys[] = {
  "Window",
  "WindowText",
  "Base",
  "AlternateBase",
  "Text",
  "Button",
  "ButtonText",
  "Highlight",
  "HighlightedText",
  "Link",
  "ToolTipBase",
  "ToolTipText",
  "BrightText",
};
static const gchar *const levels[] = { "Launcher", "Message", "Debug", "Warning", "Error", "Fatal", "FatalHighlight", NULL };

const gchar *
mesh_theme_color_key (MeshThemeColor role)
{
  return (guint) role < G_N_ELEMENTS (keys) ? keys[role] : NULL;
}

const gchar *const *
mesh_theme_log_levels (void)
{
  return levels;
}

MeshThemeData *
mesh_theme_data_new (const gchar *name)
{
  MeshThemeData *theme = g_new0 (MeshThemeData, 1);
  theme->name = g_strdup (name ? name : "");
  theme->logs = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, (GDestroyNotify) gdk_rgba_free);
  return theme;
}

MeshThemeData *
mesh_theme_data_copy (const MeshThemeData *theme)
{
  MeshThemeData *copy = mesh_theme_data_new (theme->name);
  memcpy (copy->colors, theme->colors, sizeof copy->colors);
  copy->set_colors = theme->set_colors;
  GHashTableIter iter;
  gpointer key, value;
  g_hash_table_iter_init (&iter, theme->logs);
  while (g_hash_table_iter_next (&iter, &key, &value))
    g_hash_table_insert (copy->logs, g_strdup (key), gdk_rgba_copy (value));
  return copy;
}

void
mesh_theme_data_free (MeshThemeData *theme)
{
  if (theme)
    {
      g_free (theme->name);
      g_hash_table_unref (theme->logs);
      g_free (theme);
    }
}

static MeshColor
mesh_color (GdkRGBA value)
{
  return (MeshColor){ value.red, value.green, value.blue, value.alpha };
}

static GdkRGBA
rgba (MeshColor value)
{
  return (GdkRGBA){ value.red, value.green, value.blue, value.alpha };
}

void
mesh_theme_default_colors (gboolean dark, GdkRGBA colors[MESH_THEME_COLOR_COUNT])
{
  const gchar *bright[] = { "#f3f3f3", "#1b1b1b", "#ffffff", "#f9f9f9", "#1b1b1b", "#fbfbfb", "#1b1b1b",
                            "#0078d4", "#ffffff", "#005fb8", "#ffffff", "#1b1b1b", "#c42b1c" };
  const gchar *dark_values[] = { "#31363b", "#ffffff", "#232629", "#31363b", "#ffffff", "#31363b", "#ffffff",
                                 "#2a82da", "#000000", "#2a82da", "#2a82da", "#ffffff", "#ff0000" };
  for (guint i = 0; i < MESH_THEME_COLOR_COUNT; ++i)
    gdk_rgba_parse (&colors[i], dark ? dark_values[i] : bright[i]);
}

void
mesh_theme_effective_colors (const MeshThemeData *theme, GdkRGBA colors[MESH_THEME_COLOR_COUNT])
{
  const gboolean dark = !(theme->set_colors & (1u << MESH_THEME_WINDOW)) || mesh_color_is_dark (mesh_color (theme->colors[MESH_THEME_WINDOW]));
  mesh_theme_default_colors (dark, colors);
  for (guint i = 0; i < MESH_THEME_COLOR_COUNT; ++i)
    if (theme->set_colors & (1u << i))
      colors[i] = theme->colors[i];
}

MeshThemePreviewPalette
mesh_theme_preview_palette (const GdkRGBA colors[MESH_THEME_COLOR_COUNT])
{
  MeshColor window = mesh_color (colors[MESH_THEME_WINDOW]), text = mesh_color (colors[MESH_THEME_WINDOW_TEXT]);
  return (MeshThemePreviewPalette){
    .window = window,
    .window_text = text,
    .outline = mesh_color_mix (window, text, 0.24),
    .title = mesh_color_mix (window, text, 0.08),
    .base = mesh_color (colors[MESH_THEME_BASE]),
    .text = mesh_color (colors[MESH_THEME_TEXT]),
    .highlight = mesh_color (colors[MESH_THEME_HIGHLIGHT]),
    .highlighted_text = mesh_color (colors[MESH_THEME_HIGHLIGHTED_TEXT]),
    .button = mesh_color (colors[MESH_THEME_BUTTON]),
    .button_text = mesh_color (colors[MESH_THEME_BUTTON_TEXT]),
    .link = mesh_color (colors[MESH_THEME_LINK]),
  };
}

void
mesh_theme_quick_colors (MeshThemeData *theme, const GdkRGBA *background, const GdkRGBA *text, const GdkRGBA *accent)
{
  const MeshColor bg = mesh_color (*background), fg = mesh_color (*text), mark = mesh_color (*accent);
  const MeshColor black = { 0, 0, 0, 1 }, white = { 1, 1, 1, 1 }, red = { 0.91, 0.067, 0.137, 1 };
  gboolean dark = mesh_color_is_dark (bg);
  MeshColor base = dark ? mesh_color_mix (bg, black, 0.25) : mesh_color_mix (bg, white, 0.7);
  MeshColor button = dark ? mesh_color_mix (bg, fg, 0.06) : mesh_color_mix (bg, white, 0.6);
  MeshColor readable = mesh_color_readable (fg, base, 4.5);
  theme->colors[MESH_THEME_WINDOW] = *background;
  theme->colors[MESH_THEME_WINDOW_TEXT] = rgba (mesh_color_readable (fg, bg, 4.5));
  theme->colors[MESH_THEME_BASE] = rgba (base);
  theme->colors[MESH_THEME_ALTERNATE_BASE] = rgba (mesh_color_mix (base, bg, 0.5));
  theme->colors[MESH_THEME_TEXT] = rgba (readable);
  theme->colors[MESH_THEME_BUTTON] = rgba (button);
  theme->colors[MESH_THEME_BUTTON_TEXT] = rgba (mesh_color_readable (fg, button, 4.5));
  theme->colors[MESH_THEME_TOOLTIP_BASE] = rgba (base);
  theme->colors[MESH_THEME_TOOLTIP_TEXT] = rgba (readable);
  theme->colors[MESH_THEME_BRIGHT_TEXT] = rgba (mesh_color_readable (red, base, 4.5));
  theme->colors[MESH_THEME_LINK] = rgba (mesh_color_readable (mark, base, 4.5));
  theme->colors[MESH_THEME_HIGHLIGHT] = *accent;
  theme->colors[MESH_THEME_HIGHLIGHTED_TEXT] = rgba (mesh_color_is_dark (mark) ? white : black);
  theme->set_colors = (1u << MESH_THEME_COLOR_COUNT) - 1;
}

static gboolean
id_available (const gchar *folder, const gchar *id, const gchar *const *reserved)
{
  for (guint i = 0; reserved && reserved[i]; ++i)
    {
      g_autofree gchar *left = g_utf8_casefold (id, -1);
      g_autofree gchar *right = g_utf8_casefold (reserved[i], -1);
      if (g_str_equal (left, right))
        return FALSE;
    }
  g_autofree gchar *path = g_build_filename (folder, id, NULL);
  return !g_file_test (path, G_FILE_TEST_EXISTS | G_FILE_TEST_IS_SYMLINK);
}

gchar *
mesh_theme_free_id (const gchar *folder, const gchar *name, const gchar *const *reserved)
{
  g_autofree gchar *trimmed = g_strstrip (g_strdup (name));
  g_autofree gchar *cleaned = mesh_fs_clean_filename (trimmed, '-');
  const gchar *base = cleaned;
  while (*base == '.')
    ++base;
  if (!*base)
    base = "theme";
  gchar *id = g_strdup (base);
  for (guint index = 2; !id_available (folder, id, reserved); ++index)
    {
      g_free (id);
      id = g_strdup_printf ("%s %u", base, index);
    }
  return id;
}

static gchar *
color_string (const GdkRGBA *color)
{
  return g_strdup_printf ("#%02x%02x%02x", (guint) (CLAMP (color->red, 0, 1) * 255 + 0.5),
                          (guint) (CLAMP (color->green, 0, 1) * 255 + 0.5),
                          (guint) (CLAMP (color->blue, 0, 1) * 255 + 0.5));
}

static gboolean
write_theme_file (const gchar *folder, const MeshThemeData *theme, GError **error)
{
  g_autofree gchar *path = g_build_filename (folder, "theme.json", NULL);
  g_autoptr (GBytes) previous = mesh_fs_read (path, NULL);
  g_autoptr (JsonNode) root = previous ? mesh_json_parse (previous, TRUE, NULL) : NULL;
  if (!root || !JSON_NODE_HOLDS_OBJECT (root))
    {
      g_clear_pointer (&root, json_node_unref);
      root = json_node_new (JSON_NODE_OBJECT);
      json_node_take_object (root, json_object_new ());
    }
  JsonObject *object = json_node_get_object (root);
  json_object_set_string_member (object, "name", theme->name);
  json_object_remove_member (object, "widgets");
  JsonObject *colors = mesh_json_require_object (json_object_get_member (object, "colors"), "colors", NULL);
  if (!colors)
    {
      colors = json_object_new ();
      json_object_set_object_member (object, "colors", colors);
    }
  json_object_remove_member (colors, "fadeColor");
  json_object_remove_member (colors, "fadeAmount");
  for (guint i = 0; i < MESH_THEME_COLOR_COUNT; ++i)
    if (theme->set_colors & (1u << i))
      {
        g_autofree gchar *value = color_string (&theme->colors[i]);
        json_object_set_string_member (colors, keys[i], value);
      }
    else
      json_object_remove_member (colors, keys[i]);
  g_autoptr (JsonObject) logs = json_object_new ();
  for (guint i = 0; levels[i]; ++i)
    {
      const GdkRGBA *color = g_hash_table_lookup (theme->logs, levels[i]);
      if (color)
        {
          g_autofree gchar *value = color_string (color);
          json_object_set_string_member (logs, levels[i], value);
        }
    }
  if (json_object_get_size (logs))
    json_object_set_object_member (object, "logColors", g_steal_pointer (&logs));
  else
    json_object_remove_member (object, "logColors");
  g_autofree gchar *json = json_to_string (root, TRUE);
  g_autoptr (GBytes) bytes = g_bytes_new_static (json, strlen (json));
  return mesh_fs_write (path, bytes, error);
}

gboolean
mesh_theme_write (const gchar *folder, const gchar *id, const MeshThemeData *theme, const gchar *copy_from, GError **error)
{
  g_autofree gchar *root = mesh_fs_absolute (folder);
  g_autofree gchar *path = id && *id && *id != '.' && !strpbrk (id, "/\\") ? mesh_fs_path_inside (root, id) : NULL;
  if (!path || g_file_test (path, G_FILE_TEST_IS_SYMLINK))
    {
      g_set_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_FILENAME, "Invalid theme folder: %s", id ? id : "");
      return FALSE;
    }
  if (g_file_test (path, G_FILE_TEST_IS_DIR))
    return write_theme_file (path, theme, error);
  if (!mesh_fs_ensure_directory (root, error))
    return FALSE;
  g_autofree gchar *parent = g_path_get_dirname (root);
  g_autofree gchar *temporary = g_build_filename (parent, ".theme-new-XXXXXX", NULL);
  if (!g_mkdtemp (temporary))
    {
      gint code = errno;
      g_set_error (error, G_IO_ERROR, g_io_error_from_errno (code), "%s: %s", temporary, g_strerror (code));
      return FALSE;
    }
  g_autofree gchar *staged = g_build_filename (temporary, id, NULL);
  gboolean ok = copy_from && *copy_from ? mesh_fs_copy (copy_from, staged, FALSE, NULL, NULL, error)
                                        : mesh_fs_ensure_directory (staged, error);
  if (ok && write_theme_file (staged, theme, error))
    {
      g_autoptr (GFile) source = g_file_new_for_path (staged);
      g_autoptr (GFile) target = g_file_new_for_path (path);
      ok = g_file_move (source, target, G_FILE_COPY_NONE, NULL, NULL, NULL, error);
    }
  else
    ok = FALSE;
  mesh_fs_remove (temporary, NULL);
  return ok;
}
