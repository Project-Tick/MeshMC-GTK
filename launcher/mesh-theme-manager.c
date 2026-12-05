#include <adwaita.h>

#include "mesh-desktop-integration.h"
#include "mesh-file-system.h"
#include "mesh-theme.h"

struct _MeshThemeManager
{
  GObject parent_instance;
  MeshSettings *settings;
  GdkDisplay *display;
  AdwStyleManager *system, *style;
  GtkCssProvider *palette_provider, *custom_provider;
  GtkIconTheme *icons, *fallback_icons, *colored_icons;
  gchar *folders[2], *choice[2], *built_in_icons;
  GPtrArray *entries[2], *monitors;
  MeshThemeAccentSource accent_source;
  GdkRGBA custom_accent;
  guint debounce;
  gboolean applying;
};

G_DEFINE_FINAL_TYPE (MeshThemeManager, mesh_theme_manager, G_TYPE_OBJECT)

static guint changed_signal, applied_signal, system_signal;

static void
monitor_free (gpointer data)
{
  g_file_monitor_cancel (data);
  g_object_unref (data);
}

static void
mesh_theme_manager_finalize (GObject *object)
{
  MeshThemeManager *self = MESH_THEME_MANAGER (object);
  if (self->debounce)
    g_source_remove (self->debounce);
  if (self->display)
    {
      gtk_style_context_remove_provider_for_display (self->display, GTK_STYLE_PROVIDER (self->palette_provider));
      gtk_style_context_remove_provider_for_display (self->display, GTK_STYLE_PROVIDER (self->custom_provider));
    }
  g_clear_object (&self->palette_provider);
  g_clear_object (&self->custom_provider);
  g_clear_object (&self->display);
  g_clear_object (&self->settings);
  g_clear_object (&self->icons);
  g_clear_object (&self->fallback_icons);
  g_clear_object (&self->colored_icons);
  g_ptr_array_unref (self->monitors);
  for (guint i = 0; i < G_N_ELEMENTS (self->folders); ++i)
    {
      g_clear_pointer (&self->entries[i], g_ptr_array_unref);
      g_free (self->folders[i]);
      g_free (self->choice[i]);
    }
  g_free (self->built_in_icons);
  G_OBJECT_CLASS (mesh_theme_manager_parent_class)->finalize (object);
}

static void
mesh_theme_manager_class_init (MeshThemeManagerClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = mesh_theme_manager_finalize;
  GType type = G_TYPE_FROM_CLASS (klass);
  changed_signal = g_signal_new ("entries-changed", type, G_SIGNAL_RUN_LAST, 0, NULL, NULL, NULL, G_TYPE_NONE, 0);
  applied_signal = g_signal_new ("applied", type, G_SIGNAL_RUN_LAST, 0, NULL, NULL, NULL, G_TYPE_NONE, 0);
  system_signal = g_signal_new ("system-changed", type, G_SIGNAL_RUN_LAST, 0, NULL, NULL, NULL, G_TYPE_NONE, 0);
}

static void
mesh_theme_manager_init (MeshThemeManager *self)
{
  self->monitors = g_ptr_array_new_with_free_func (monitor_free);
  self->palette_provider = gtk_css_provider_new ();
  self->custom_provider = gtk_css_provider_new ();
}

static gchar *
setting_string (MeshThemeManager *self, const gchar *key)
{
  g_autoptr (GVariant) value = mesh_settings_get (self->settings, key);
  return value && g_variant_is_of_type (value, G_VARIANT_TYPE_STRING) ? g_variant_dup_string (value, NULL) : g_strdup ("");
}

const GPtrArray *
mesh_theme_manager_entries (MeshThemeManager *self, MeshThemeKind kind)
{
  return self->entries[kind];
}

const MeshThemeEntry *
mesh_theme_manager_entry (MeshThemeManager *self, MeshThemeKind kind, const gchar *id)
{
  const GPtrArray *rows = self->entries[kind];
  for (guint i = 0; rows && i < rows->len; ++i)
    {
      const MeshThemeEntry *entry = rows->pdata[i];
      if (g_strcmp0 (entry->id, id) == 0)
        return entry;
    }
  return NULL;
}

const gchar *
mesh_theme_manager_folder (MeshThemeManager *self, MeshThemeKind kind)
{
  return self->folders[kind];
}

const gchar *
mesh_theme_manager_choice (MeshThemeManager *self, MeshThemeKind kind)
{
  return self->choice[kind];
}

MeshThemeAccentSource
mesh_theme_manager_accent_source (MeshThemeManager *self)
{
  return self->accent_source;
}

const GdkRGBA *
mesh_theme_manager_custom_accent (MeshThemeManager *self)
{
  return &self->custom_accent;
}

void
mesh_theme_manager_system_accent (MeshThemeManager *self, GdkRGBA *color)
{
#if ADW_CHECK_VERSION(1, 6, 0)
  g_autoptr (GdkRGBA) system = adw_style_manager_get_accent_color_rgba (self->system);
  if (system)
    {
      *color = *system;
      return;
    }
#else
  (void) self;
#endif
  gdk_rgba_parse (color, "#3584e4");
}

static MeshColor
mesh_color (GdkRGBA value)
{
  return (MeshColor) { value.red, value.green, value.blue, value.alpha };
}

static GdkRGBA
rgba (MeshColor value)
{
  return (GdkRGBA) { value.red, value.green, value.blue, value.alpha };
}

void
mesh_theme_manager_palette (MeshThemeManager *self, const gchar *id, GdkRGBA colors[MESH_THEME_COLOR_COUNT])
{
  const MeshThemeEntry *entry = mesh_theme_manager_entry (self, MESH_THEME_COLORS, id);
  if (entry && entry->data && !entry->error && !g_str_equal (entry->id, "system"))
    mesh_theme_effective_colors (entry->data, colors);
  else
    {
      gboolean dark = adw_style_manager_get_dark (self->system);
      mesh_theme_default_colors (dark, colors);
      const gchar *gtk_palette[] = {
        dark ? "#242424" : "#fafafa", dark ? "#ffffff" : "#2e3436",
        dark ? "#1e1e1e" : "#ffffff", dark ? "#303030" : "#f2f2f2",
        dark ? "#ffffff" : "#2e3436", dark ? "#383838" : "#ebebeb",
      };
      for (guint i = 0; i < G_N_ELEMENTS (gtk_palette); ++i)
        gdk_rgba_parse (&colors[i], gtk_palette[i]);
      mesh_theme_manager_system_accent (self, &colors[MESH_THEME_HIGHLIGHT]);
    }
}

MeshThemeData *
mesh_theme_manager_editor_data (MeshThemeManager *self, const gchar *id)
{
  const MeshThemeEntry *entry = mesh_theme_manager_entry (self, MESH_THEME_COLORS, id);
  if (!entry || !entry->data || entry->error)
    return NULL;
  MeshThemeData *result = mesh_theme_data_copy (entry->data);
  mesh_theme_manager_palette (self, id, result->colors);
  result->set_colors = (1u << MESH_THEME_COLOR_COUNT) - 1;
  return result;
}

GHashTable *
mesh_theme_manager_log_colors (MeshThemeManager *self)
{
  const MeshThemeEntry *entry = mesh_theme_manager_entry (self, MESH_THEME_COLORS, self->choice[MESH_THEME_COLORS]);
  return entry && entry->data ? entry->data->logs : NULL;
}

GtkIconTheme *
mesh_theme_manager_icons_for (MeshThemeManager *self, const gchar *id)
{
  return mesh_icon_theme_new (self->built_in_icons, self->folders[MESH_THEME_ICONS], id);
}

GdkPaintable *
mesh_theme_manager_lookup_icon (MeshThemeManager *self, const gchar *name, gint size, gint scale)
{
  if (!self->icons || !name)
    return NULL;
  GtkIconTheme *display_theme = self->display ? gtk_icon_theme_get_for_display (self->display) : NULL;
  GtkIconTheme *themes[] = { self->icons, self->fallback_icons, self->colored_icons, display_theme };
  for (guint i = 0; i < G_N_ELEMENTS (themes); ++i)
    if (themes[i] && gtk_icon_theme_has_icon (themes[i], name))
      return GDK_PAINTABLE (gtk_icon_theme_lookup_icon (themes[i], name, NULL, size, scale, GTK_TEXT_DIR_NONE, 0));
  const gchar *alias = g_str_equal (name, "logo") ? mesh_desktop_application_id () :
    g_str_equal (name, "accounts") ? "noaccount" : NULL;
  return alias ? mesh_theme_manager_lookup_icon (self, alias, size, scale) : NULL;
}

GIcon *
mesh_theme_manager_icon (MeshThemeManager *self, const gchar *name)
{
  g_autoptr (GdkPaintable) paintable = mesh_theme_manager_lookup_icon (self, name, 32, 1);
  GFile *file = paintable && GTK_IS_ICON_PAINTABLE (paintable) ? gtk_icon_paintable_get_file (GTK_ICON_PAINTABLE (paintable)) : NULL;
  return file ? g_file_icon_new (file) : g_themed_icon_new (name);
}

static void
define (GString *css, GString *variables, const gchar *name, const GdkRGBA *color)
{
  g_autofree gchar *text = gdk_rgba_to_string (color);
  g_string_append_printf (css, "@define-color %s %s;\n", name, text);
  if (variables)
    {
      g_autofree gchar *variable = g_strdelimit (g_strdup (name), "_", '-');
      g_string_append_printf (variables, "  --%s: %s;\n", variable, text);
    }
}

static void
apply (MeshThemeManager *self)
{
  if (self->applying)
    return;
  self->applying = TRUE;
  const gchar *id = self->choice[MESH_THEME_COLORS];
  const gboolean system = g_strcmp0 (id, "system") == 0;
  const gboolean high_contrast = adw_style_manager_get_high_contrast (self->system);
  const MeshThemeEntry *entry = mesh_theme_manager_entry (self, MESH_THEME_COLORS, id);
  GdkRGBA c[MESH_THEME_COLOR_COUNT];
  mesh_theme_manager_palette (self, id, c);
  gboolean dark = mesh_color_is_dark (mesh_color (c[MESH_THEME_WINDOW]));
  if (self->style)
    adw_style_manager_set_color_scheme (self->style, system || high_contrast ? ADW_COLOR_SCHEME_DEFAULT :
      dark ? ADW_COLOR_SCHEME_FORCE_DARK : ADW_COLOR_SCHEME_FORCE_LIGHT);
  g_autoptr (GString) css = g_string_new (
    ".mesh-instance-window .mesh-page-list { padding: 3px; }\n"
    ".mesh-instance-window .mesh-page-list row { min-height: 26px; margin: 0; padding: 3px 6px; }\n"
    ".mesh-instance-window .mesh-page-heading { padding: 6px 6px 0; }\n"
    ".mesh-instance-window .mesh-instance-toolbar { padding: 0 6px 0 0; }\n"
    ".mesh-instance-window .mesh-instance-toolbar button { min-height: 24px; padding: 2px 8px; }\n");
  g_autoptr (GString) variables = gtk_check_version (4, 16, 0) == NULL ? g_string_new (":root {\n") : NULL;
  if (!high_contrast && !system)
    {
      static const struct { const gchar *key; MeshThemeColor role; } roles[] = {
        { "window_bg_color", MESH_THEME_WINDOW }, { "window_fg_color", MESH_THEME_WINDOW_TEXT },
        { "headerbar_bg_color", MESH_THEME_WINDOW }, { "headerbar_fg_color", MESH_THEME_WINDOW_TEXT },
        { "headerbar_backdrop_color", MESH_THEME_WINDOW }, { "view_bg_color", MESH_THEME_BASE }, { "view_fg_color", MESH_THEME_TEXT },
        { "card_bg_color", MESH_THEME_BASE }, { "card_fg_color", MESH_THEME_TEXT },
        { "popover_bg_color", MESH_THEME_BUTTON }, { "popover_fg_color", MESH_THEME_BUTTON_TEXT },
        { "dialog_bg_color", MESH_THEME_WINDOW }, { "dialog_fg_color", MESH_THEME_WINDOW_TEXT },
        { "sidebar_bg_color", MESH_THEME_ALTERNATE_BASE }, { "sidebar_fg_color", MESH_THEME_WINDOW_TEXT },
        { "sidebar_backdrop_color", MESH_THEME_WINDOW }, { "link_color", MESH_THEME_LINK },
      };
      for (guint i = 0; i < G_N_ELEMENTS (roles); ++i)
        define (css, variables, roles[i].key, &c[roles[i].role]);
    }
  if (!high_contrast && !(system && self->accent_source != MESH_THEME_ACCENT_CUSTOM))
    {
      GdkRGBA accent = c[MESH_THEME_HIGHLIGHT];
      if (self->accent_source == MESH_THEME_ACCENT_SYSTEM)
        mesh_theme_manager_system_accent (self, &accent);
      else if (self->accent_source == MESH_THEME_ACCENT_CUSTOM)
        accent = self->custom_accent;
      MeshColor highlight = mesh_color (accent);
      GdkRGBA foreground = rgba (mesh_color_readable (mesh_color (c[MESH_THEME_HIGHLIGHTED_TEXT]), highlight, 4.5));
      GdkRGBA standalone = rgba (mesh_color_readable (highlight, mesh_color (c[MESH_THEME_WINDOW]), 4.5));
      define (css, variables, "accent_bg_color", &accent);
      define (css, variables, "accent_fg_color", &foreground);
      define (css, variables, "accent_color", &standalone);
    }
  if (!high_contrast)
    {
      GdkRGBA accent = c[MESH_THEME_HIGHLIGHT];
      if (self->accent_source == MESH_THEME_ACCENT_SYSTEM)
        mesh_theme_manager_system_accent (self, &accent);
      else if (self->accent_source == MESH_THEME_ACCENT_CUSTOM)
        accent = self->custom_accent;
      define (css, NULL, "mesh_window", &c[MESH_THEME_WINDOW]);
      define (css, NULL, "mesh_window_text", &c[MESH_THEME_WINDOW_TEXT]);
      define (css, NULL, "mesh_button", &c[MESH_THEME_BUTTON]);
      define (css, NULL, "mesh_button_text", &c[MESH_THEME_BUTTON_TEXT]);
      define (css, NULL, "mesh_base", &c[MESH_THEME_BASE]);
      define (css, NULL, "mesh_alternate_base", &c[MESH_THEME_ALTERNATE_BASE]);
      define (css, NULL, "mesh_accent_text", &c[MESH_THEME_HIGHLIGHTED_TEXT]);
      define (css, NULL, "mesh_link", &c[MESH_THEME_LINK]);
      define (css, NULL, "mesh_bright_text", &c[MESH_THEME_BRIGHT_TEXT]);
      define (css, NULL, "mesh_tooltip_base", &c[MESH_THEME_TOOLTIP_BASE]);
      define (css, NULL, "mesh_tooltip_text", &c[MESH_THEME_TOOLTIP_TEXT]);
      define (css, NULL, "mesh_text", &c[MESH_THEME_TEXT]);
      define (css, NULL, "mesh_accent", &accent);
      g_string_append (css,
        "#MainWindow .mesh-toolbar, #MainWindow .mesh-statusbar, #instanceToolBarScroll {"
        "  background-color: @mesh_window; color: @mesh_window_text;"
        "}\n"
        "#MainWindow .mesh-toolbar { padding: 3px; }\n"
        "#MainWindow .mesh-statusbar { padding: 2px 6px; }\n"
        "#MainWindow .mesh-instance-toolbar button { min-height: 18px; padding: 3px 6px; border-radius: 4px; }\n"
        "#MainWindow .mesh-toolbar button.flat:hover, #MainWindow .mesh-toolbar button.flat:checked {"
        "  background-color: @mesh_button; color: @mesh_button_text;"
        "}\n"
        "#instanceView { background-color: @mesh_base; color: @mesh_text; }\n"
        "#instanceView flowboxchild { border: 1px solid transparent; padding: 0; border-radius: 4px; background: none; color: @mesh_text; }\n"
        "#instanceView flowboxchild:hover { border-color: alpha(@mesh_text, 0.2); background-color: alpha(@mesh_text, 0.08); }\n"
        "#instanceView flowboxchild:selected { border-color: alpha(@mesh_accent, 0.85); background-color: alpha(@mesh_accent, 0.3); }\n"
        "#instanceView flowboxchild:selected:hover { background-color: alpha(@mesh_accent, 0.45); }\n"
        "#instanceView .mesh-instance-name { background-color: alpha(@mesh_window, 0.63); border-radius: 3px; }\n"
        "#instanceView flowboxchild:selected .mesh-instance-name, #instanceView flowboxchild:hover .mesh-instance-name { background: none; }\n");
    }
  if (variables)
    {
      g_string_append (variables, "}\n");
      g_string_append (css, variables->str);
    }
  if (!system && !high_contrast)
    {
      g_autofree gchar *back = gdk_rgba_to_string (&c[MESH_THEME_TOOLTIP_BASE]);
      g_autofree gchar *front = gdk_rgba_to_string (&c[MESH_THEME_TOOLTIP_TEXT]);
      g_string_append_printf (css, "tooltip { background-color: %s; color: %s; }\n", back, front);
    }
  gtk_css_provider_load_from_string (self->palette_provider, css->str);
  if (entry && entry->stylesheet && !high_contrast && entry->qt_stylesheet)
    {
      g_autoptr (GFile) file = g_file_new_for_path (entry->stylesheet);
      g_autoptr (GBytes) bytes = mesh_fs_read_limited (file, 4 * 1024 * 1024, NULL, NULL);
      gsize length = 0;
      const gchar *data = bytes ? g_bytes_get_data (bytes, &length) : NULL;
      g_autofree gchar *source = data ? g_strndup (data, length) : NULL;
      g_autofree gchar *converted = source ? mesh_theme_translate_qt_stylesheet (source, entry->folder) : NULL;
      gtk_css_provider_load_from_string (self->custom_provider, converted ? converted : "");
    }
  else if (entry && entry->stylesheet && !high_contrast)
    gtk_css_provider_load_from_path (self->custom_provider, entry->stylesheet);
  else
    gtk_css_provider_load_from_string (self->custom_provider, "");
  self->applying = FALSE;
  g_signal_emit (self, applied_signal, 0);
}

static void
system_changed (AdwStyleManager *manager, GParamSpec *property, MeshThemeManager *self)
{
  (void) manager;
  (void) property;
  apply (self);
  g_signal_emit (self, system_signal, 0);
}

static gboolean
rescan_due (gpointer data)
{
  MeshThemeManager *self = data;
  self->debounce = 0;
  mesh_theme_manager_rescan (self);
  return G_SOURCE_REMOVE;
}

static void
file_changed (GFileMonitor *monitor, GFile *file, GFile *other, GFileMonitorEvent event, MeshThemeManager *self)
{
  (void) monitor;
  (void) file;
  (void) other;
  (void) event;
  if (self->debounce)
    g_source_remove (self->debounce);
  self->debounce = g_timeout_add (200, rescan_due, self);
}

static void
watch (MeshThemeManager *self, const gchar *path, gboolean directory)
{
  g_autoptr (GFile) file = g_file_new_for_path (path);
  GFileMonitor *monitor = directory ? g_file_monitor_directory (file, G_FILE_MONITOR_WATCH_MOVES, NULL, NULL) :
    g_file_monitor_file (file, G_FILE_MONITOR_WATCH_MOVES, NULL, NULL);
  if (!monitor)
    return;
  g_signal_connect_object (monitor, "changed", G_CALLBACK (file_changed), self, 0);
  g_ptr_array_add (self->monitors, monitor);
}

static const gchar *
default_choice (MeshThemeKind kind)
{
  return kind == MESH_THEME_COLORS ? "system" : "pe_colored";
}

static void
restore_choices (MeshThemeManager *self)
{
  const gchar *keys[] = { "Theme", "IconTheme" };
  for (guint i = 0; i < G_N_ELEMENTS (keys); ++i)
    {
      g_autofree gchar *id = setting_string (self, keys[i]);
      const MeshThemeEntry *entry = mesh_theme_manager_entry (self, i, id);
      g_set_str (&self->choice[i], entry && !entry->error ? id : default_choice (i));
    }
  g_autofree gchar *source = setting_string (self, "AccentSource");
  self->accent_source = g_strcmp0 (source, "custom") == 0 ? MESH_THEME_ACCENT_CUSTOM :
    g_strcmp0 (source, "theme") == 0 ? MESH_THEME_ACCENT_THEME : MESH_THEME_ACCENT_SYSTEM;
  g_autofree gchar *custom = setting_string (self, "AccentColor");
  if (!mesh_theme_parse_color (custom, &self->custom_accent))
    gdk_rgba_parse (&self->custom_accent, "#0078d4");
}

void
mesh_theme_manager_rescan (MeshThemeManager *self)
{
  if (self->debounce)
    g_clear_handle_id (&self->debounce, g_source_remove);
  g_ptr_array_set_size (self->monitors, 0);
  for (guint i = 0; i < 2; ++i)
    {
      g_clear_pointer (&self->entries[i], g_ptr_array_unref);
      self->entries[i] = i == MESH_THEME_COLORS ? mesh_theme_list_scan (self->folders[i]) : mesh_icon_theme_list_scan (self->folders[i]);
      watch (self, self->folders[i], TRUE);
      for (guint j = 0; j < self->entries[i]->len; ++j)
        {
          const MeshThemeEntry *entry = self->entries[i]->pdata[j];
          if (entry->folder)
            watch (self, entry->folder, TRUE);
          if (entry->stylesheet)
            watch (self, entry->stylesheet, FALSE);
        }
    }
  restore_choices (self);
  g_clear_object (&self->icons);
  self->icons = mesh_theme_manager_icons_for (self, self->choice[MESH_THEME_ICONS]);
  g_signal_emit (self, changed_signal, 0);
  apply (self);
}

MeshThemeManager *
mesh_theme_manager_new (MeshSettings *settings, const gchar *directory, const gchar *built_in_icons, GdkDisplay *display)
{
  MeshThemeManager *self = g_object_new (MESH_TYPE_THEME_MANAGER, NULL);
  self->settings = g_object_ref (settings);
  self->display = display ? g_object_ref (display) : NULL;
  self->built_in_icons = g_strdup (built_in_icons);
  self->folders[MESH_THEME_COLORS] = g_build_filename (directory, "themes", NULL);
  self->folders[MESH_THEME_ICONS] = g_build_filename (directory, "iconthemes", NULL);
  self->fallback_icons = mesh_icon_theme_new (self->built_in_icons, NULL, "multimc");
  self->colored_icons = mesh_icon_theme_new (self->built_in_icons, NULL, "pe_colored");
  self->system = adw_style_manager_get_default ();
  self->style = display ? adw_style_manager_get_for_display (display) : NULL;
  const gchar *keys[] = { "Theme", "ThemeStyle", "AccentSource", "AccentColor", "IconTheme" };
  for (guint i = 0; i < G_N_ELEMENTS (keys); ++i)
    if (!mesh_settings_contains (settings, keys[i]))
      mesh_settings_register_key (settings, keys[i], g_variant_new_string (g_str_equal (keys[i], "IconTheme") ? "pe_colored" : ""));
  for (guint i = 0; i < G_N_ELEMENTS (self->folders); ++i)
    mesh_fs_ensure_directory (self->folders[i], NULL);
  if (display)
    {
      gtk_style_context_add_provider_for_display (display, GTK_STYLE_PROVIDER (self->palette_provider), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
      gtk_style_context_add_provider_for_display (display, GTK_STYLE_PROVIDER (self->custom_provider), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION + 1);
    }
  g_signal_connect_object (self->system, "notify::dark", G_CALLBACK (system_changed), self, 0);
  g_signal_connect_object (self->system, "notify::high-contrast", G_CALLBACK (system_changed), self, 0);
#if ADW_CHECK_VERSION(1, 6, 0)
  g_signal_connect_object (self->system, "notify::accent-color", G_CALLBACK (system_changed), self, 0);
#endif
  mesh_theme_manager_rescan (self);
  return self;
}

void
mesh_theme_manager_preview (MeshThemeManager *self, const gchar *id, MeshThemeAccentSource source, const GdkRGBA *accent)
{
  const MeshThemeEntry *entry = mesh_theme_manager_entry (self, MESH_THEME_COLORS, id);
  if (!entry || entry->error || (guint) source > MESH_THEME_ACCENT_CUSTOM)
    return;
  if (accent)
    self->custom_accent = *accent;
  self->accent_source = source;
  g_set_str (&self->choice[MESH_THEME_COLORS], id);
  apply (self);
}

void
mesh_theme_manager_restore (MeshThemeManager *self)
{
  restore_choices (self);
  apply (self);
}

gboolean
mesh_theme_manager_choose (MeshThemeManager *self, const gchar *id, MeshThemeAccentSource source, const GdkRGBA *accent, GError **error)
{
  const MeshThemeEntry *entry = mesh_theme_manager_entry (self, MESH_THEME_COLORS, id);
  if (!entry || entry->error || (guint) source > MESH_THEME_ACCENT_CUSTOM)
    return FALSE;
  const gchar *names[] = { "theme", "system", "custom" };
  const GdkRGBA *color = accent ? accent : &self->custom_accent;
  g_autofree gchar *encoded = g_strdup_printf ("#%02x%02x%02x", (guint) (CLAMP (color->red, 0, 1) * 255 + 0.5),
    (guint) (CLAMP (color->green, 0, 1) * 255 + 0.5), (guint) (CLAMP (color->blue, 0, 1) * 255 + 0.5));
  if (!mesh_settings_set (self->settings, "Theme", g_variant_new_string (id), error) ||
      !mesh_settings_set (self->settings, "AccentSource", g_variant_new_string (names[source]), error) ||
      !mesh_settings_set (self->settings, "AccentColor", g_variant_new_string (encoded), error))
    return FALSE;
  self->custom_accent = *color;
  self->accent_source = source;
  g_set_str (&self->choice[MESH_THEME_COLORS], id);
  apply (self);
  return TRUE;
}

gboolean
mesh_theme_manager_choose_icons (MeshThemeManager *self, const gchar *id, GError **error)
{
  const MeshThemeEntry *entry = mesh_theme_manager_entry (self, MESH_THEME_ICONS, id);
  if (!entry || entry->error || !mesh_settings_set (self->settings, "IconTheme", g_variant_new_string (id), error))
    return FALSE;
  g_set_str (&self->choice[MESH_THEME_ICONS], id);
  g_clear_object (&self->icons);
  self->icons = mesh_theme_manager_icons_for (self, id);
  g_signal_emit (self, applied_signal, 0);
  return TRUE;
}
