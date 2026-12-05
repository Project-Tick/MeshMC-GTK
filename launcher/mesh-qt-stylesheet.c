#include "mesh-file-system.h"
#include "mesh-theme.h"

typedef struct
{
  const gchar *qt;
  const gchar *css;
} CssName;

static const CssName widget_names[] = {
  { "QWidget", "*" }, { "QMainWindow", "#MainWindow" }, { "QDialog", "window" },
  { "QToolBar", ".mesh-toolbar" }, { "QStatusBar", "#statusBar" },
  { "QToolButton", "button" }, { "LabeledToolButton", "button" }, { "QPushButton", "button" },
  { "QLabel", "label" }, { "QToolTip", "tooltip" }, { "QMenu", "popover.menu" },
  { "QMenuBar", "menubar" }, { "QLineEdit", "entry" }, { "QTextEdit", "textview" },
  { "QPlainTextEdit", "textview" }, { "QComboBox", "dropdown" }, { "QSpinBox", "spinbutton" },
  { "QCheckBox", "checkbutton" }, { "QRadioButton", "checkbutton" }, { "QSlider", "scale" },
  { "QScrollBar", "scrollbar" }, { "QProgressBar", "progressbar" }, { "QTabWidget", "notebook" },
  { "QTabBar", "tabs" }, { "QGroupBox", "frame" }, { "QListView", "listview" }, { "QTableView", "columnview" },
  { "QTreeView", "columnview" }, { "InstanceView", "#instanceView" },
};

static const CssName states[] = {
  { "hover", ":hover" }, { "pressed", ":active" }, { "active", ":active" },
  { "checked", ":checked" }, { "on", ":checked" }, { "disabled", ":disabled" },
  { "focus", ":focus" }, { "selected", ":selected" }, { "indeterminate", ":indeterminate" },
};

static const CssName roles[] = {
  { "window", "@mesh_window" }, { "window-text", "@mesh_window_text" },
  { "button", "@mesh_button" }, { "button-text", "@mesh_button_text" },
  { "base", "@mesh_base" }, { "alternate-base", "@mesh_alternate_base" }, { "text", "@mesh_text" },
  { "highlight", "@mesh_accent" }, { "highlighted-text", "@mesh_accent_text" },
  { "link", "@mesh_link" }, { "bright-text", "@mesh_bright_text" },
  { "tooltip-base", "@mesh_tooltip_base" }, { "tooltip-text", "@mesh_tooltip_text" },
};

static const gchar *
lookup (const CssName *names, gsize count, const gchar *qt)
{
  for (guint i = 0; i < count; ++i)
    if (g_str_equal (qt, names[i].qt))
      return names[i].css;
  return NULL;
}

static gboolean
is_identifier (gchar ch)
{
  return g_ascii_isalnum (ch) || ch == '-' || ch == '_';
}

static gboolean
translate_selector_part (GString *css, const gchar *token, const gchar *end)
{
  const gchar *cursor = token;
  while (cursor < end && is_identifier (*cursor))
    ++cursor;
  g_autofree gchar *name = g_strndup (token, cursor - token);
  if (*name)
    {
      const gchar *mapped = lookup (widget_names, G_N_ELEMENTS (widget_names), name);
      if (!mapped)
        return FALSE;
      if (cursor == end || *cursor != '#')
        g_string_append (css, mapped);
    }
  else if (cursor < end && *cursor == '*')
    {
      g_string_append_c (css, '*');
      ++cursor;
    }
  else if (cursor == end || *cursor != '#')
    return FALSE;
  if (cursor < end && *cursor == '#')
    {
      const gchar *id = cursor++;
      while (cursor < end && is_identifier (*cursor))
        ++cursor;
      if (cursor == id + 1)
        return FALSE;
      g_string_append_len (css, id, cursor - id);
    }
  while (cursor < end)
    {
      if (*cursor++ != ':')
        return FALSE;
      const gchar *start = cursor;
      while (cursor < end && is_identifier (*cursor))
        ++cursor;
      g_autofree gchar *state = g_strndup (start, cursor - start);
      const gchar *mapped = lookup (states, G_N_ELEMENTS (states), state);
      if (!mapped)
        return FALSE;
      g_string_append (css, mapped);
    }
  return TRUE;
}

static gchar *
translate_selector (const gchar *selector)
{
  g_autoptr (GString) css = g_string_new (NULL);
  gboolean needs_part = TRUE;
  for (const gchar *cursor = selector; *cursor;)
    {
      if (g_ascii_isspace (*cursor))
        {
          do
            ++cursor;
          while (g_ascii_isspace (*cursor));
          if (!needs_part && *cursor != '>' && *cursor)
            {
              needs_part = TRUE;
              g_string_append_c (css, ' ');
            }
        }
      else if (*cursor == '>' && !needs_part)
        {
          g_string_append (css, " > ");
          needs_part = TRUE;
          ++cursor;
        }
      else if (needs_part)
        {
          const gchar *start = cursor;
          while (*cursor && *cursor != '>' && !g_ascii_isspace (*cursor))
            ++cursor;
          if (cursor == start || !translate_selector_part (css, start, cursor))
            return NULL;
          needs_part = FALSE;
        }
      else
        return NULL;
    }
  return needs_part ? NULL : g_string_free (g_steal_pointer (&css), FALSE);
}

static gboolean
supported_property (const gchar *property)
{
  const gchar *const exact[] = {
    "background", "background-color", "background-image", "background-position", "background-repeat",
    "color", "font", "font-family", "font-size", "font-style", "font-weight",
    "min-width", "min-height", "border", "margin", "padding", NULL,
  };
  if (g_strv_contains (exact, property))
    return TRUE;
  return g_str_has_prefix (property, "border-") || g_str_has_prefix (property, "padding-") || g_str_has_prefix (property, "margin-");
}

static gchar *
asset_url (const gchar *folder, const gchar *value)
{
  g_autofree gchar *name = g_strstrip (g_strdup (value));
  gsize length = strlen (name);
  if (length > 1 && (*name == '"' || *name == '\'') && name[length - 1] == *name)
    {
      name[length - 1] = '\0';
      memmove (name, name + 1, length - 1);
    }
  const gchar *path = g_str_has_prefix (name, "theme:") ? name + 6 : name;
  if (g_path_is_absolute (path) || strchr (path, ':'))
    return NULL;
  g_autofree gchar *absolute = mesh_fs_path_inside (folder, path);
  if (!absolute || !g_file_test (absolute, G_FILE_TEST_IS_REGULAR))
    return NULL;
  return g_filename_to_uri (absolute, NULL, NULL);
}

static gchar *
translate_value (const gchar *value, const gchar *folder, GRegex *function)
{
  g_autoptr (GMatchInfo) match = NULL;
  g_regex_match (function, value, 0, &match);
  g_autoptr (GString) css = g_string_new (NULL);
  gint previous = 0;
  while (g_match_info_matches (match))
    {
      gint start, end;
      g_match_info_fetch_pos (match, 0, &start, &end);
      g_autofree gchar *name = g_match_info_fetch (match, 1);
      g_autofree gchar *argument = g_match_info_fetch (match, 2);
      g_string_append_len (css, value + previous, start - previous);
      if (g_str_equal (name, "palette"))
        {
          g_autofree gchar *role = g_ascii_strdown (g_strstrip (argument), -1);
          const gchar *mapped = lookup (roles, G_N_ELEMENTS (roles), role);
          if (!mapped)
            return NULL;
          g_string_append (css, mapped);
        }
      else
        {
          g_autofree gchar *uri = asset_url (folder, argument);
          if (!uri)
            return NULL;
          g_string_append_printf (css, "url(\"%s\")", uri);
        }
      previous = end;
      g_match_info_next (match, NULL);
    }
  g_string_append (css, value + previous);
  return g_string_free (g_steal_pointer (&css), FALSE);
}

static void
parse_problem (GtkCssProvider *provider, GtkCssSection *section, GError *error, gpointer data)
{
  (void) provider;
  (void) section;
  if (error->domain == GTK_CSS_PARSER_ERROR)
    *(gboolean *) data = TRUE;
}

gchar *
mesh_theme_translate_qt_stylesheet (const gchar *source, const gchar *folder)
{
  g_autoptr (GRegex) comments = g_regex_new ("/\\*.*?\\*/", G_REGEX_DOTALL, 0, NULL);
  g_autoptr (GRegex) rules = g_regex_new ("([^{}]+)\\{([^{}]*)\\}", 0, 0, NULL);
  g_autoptr (GRegex) function = g_regex_new ("(?<![\\w-])(palette|url)\\(([^()]*)\\)", 0, 0, NULL);
  g_autofree gchar *text = g_regex_replace_literal (comments, source, -1, 0, "", 0, NULL);
  g_autoptr (GtkCssProvider) probe = gtk_css_provider_new ();
  gboolean invalid = FALSE;
  g_signal_connect (probe, "parsing-error", G_CALLBACK (parse_problem), &invalid);
  g_autoptr (GString) output = g_string_new (NULL);
  g_autoptr (GMatchInfo) match = NULL;
  g_regex_match (rules, text, 0, &match);
  while (g_match_info_matches (match))
    {
      g_autofree gchar *selectors = g_match_info_fetch (match, 1);
      g_auto (GStrv) parts = g_strsplit (selectors, ",", -1);
      g_autoptr (GString) css = g_string_new (NULL);
      for (guint i = 0; parts[i]; ++i)
        {
          g_autofree gchar *part = translate_selector (g_strstrip (parts[i]));
          if (part)
            {
              if (css->len)
                g_string_append (css, ", ");
              g_string_append (css, part);
            }
        }
      if (css->len)
        {
          g_autofree gchar *body = g_match_info_fetch (match, 2);
          g_auto (GStrv) declarations = g_strsplit (body, ";", -1);
          g_autoptr (GString) converted = g_string_new (NULL);
          for (guint i = 0; declarations[i]; ++i)
            {
              gchar *value = strchr (declarations[i], ':');
              if (!value)
                continue;
              *value++ = '\0';
              const gchar *property = g_strstrip (declarations[i]);
              if (!supported_property (property))
                continue;
              g_autofree gchar *translated = translate_value (g_strstrip (value), folder, function);
              if (!translated)
                continue;
              g_autofree gchar *rule = g_strdup_printf ("%s { %s: %s; }", css->str, property, translated);
              invalid = FALSE;
              gtk_css_provider_load_from_string (probe, rule);
              if (!invalid)
                g_string_append_printf (converted, "  %s: %s;\n", property, translated);
            }
          if (converted->len)
            g_string_append_printf (output, "%s {\n%s}\n", css->str, converted->str);
        }
      g_match_info_next (match, NULL);
    }
  return g_string_free (g_steal_pointer (&output), FALSE);
}
