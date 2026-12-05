#include "mesh-desktop-services.h"
#include "mesh-dialogs.h"
#include "mesh-theme.h"
#include "mesh-settings-page.h"
#include "mesh-wizard.h"

typedef struct
{
  GtkWidget *widget, *tabs, *lists[2], *edit, *exports[2], *deletes[2], *console;
  GtkFontDialogButton *font;
  AdwSpinRow *font_size;
  MeshThemeManager *themes;
  gboolean setup;
} Appearance;

typedef struct
{
  GtkWidget *page;
  MeshThemeKind kind;
  gchar *id, *path;
  MeshThemeArchive *archive;
} ThemeFile;

typedef enum { IMPORT, OPEN_FOLDER, EDIT, EXPORT, DELETE } ThemeAction;
static const gchar *const tab_ids[] = { "theme", "icons" };

static Appearance *
appearance (GtkWidget *widget)
{
  return g_object_get_data (G_OBJECT (widget), "mesh-appearance");
}

static void
appearance_free (gpointer data)
{
  Appearance *page = data;
  g_object_unref (page->themes);
  g_free (page);
}

static GtkWindow *
parent_window (Appearance *page)
{
  GtkRoot *root = gtk_widget_get_root (page->widget);
  return GTK_IS_WINDOW (root) ? GTK_WINDOW (root) : NULL;
}

static gboolean
is_open (Appearance *page)
{
  return parent_window (page) != NULL;
}

static void
show_error (Appearance *page, const gchar *title, const GError *error)
{
  if (error && is_open (page))
    mesh_custom_message_box_show (page->widget, title, error->message);
}

static ThemeFile *
theme_file_new (Appearance *page, MeshThemeKind kind, const gchar *id)
{
  ThemeFile *file = g_new0 (ThemeFile, 1);
  file->page = g_object_ref (page->widget);
  file->kind = kind;
  file->id = g_strdup (id);
  return file;
}

static void
theme_file_free (ThemeFile *file)
{
  g_object_unref (file->page);
  g_free (file->id);
  g_free (file->path);
  g_clear_pointer (&file->archive, mesh_theme_archive_free);
  g_free (file);
}

G_DEFINE_AUTOPTR_CLEANUP_FUNC (ThemeFile, theme_file_free)

static void
update_console (Appearance *page)
{
  PangoFontDescription *font = gtk_font_dialog_button_get_font_desc (page->font);
  GdkRGBA colors[MESH_THEME_COLOR_COUNT];
  mesh_theme_manager_palette (page->themes, mesh_theme_manager_choice (page->themes, MESH_THEME_COLORS), colors);
  mesh_log_view_set_palette (page->console, &colors[MESH_THEME_BASE]);
  mesh_log_view_set_style (page->console, font ? pango_font_description_get_family (font) : NULL,
                           adw_spin_row_get_value (page->font_size), mesh_theme_manager_log_colors (page->themes));
}

static void
font_changed (GObject *object, GParamSpec *property, Appearance *page)
{
  (void) object;
  (void) property;
  MeshSettings *settings = page_settings (page->widget);
  PangoFontDescription *description = gtk_font_dialog_button_get_font_desc (page->font);
  const gchar *family = description ? pango_font_description_get_family (description) : NULL;
  gint size = adw_spin_row_get_value (page->font_size);
  g_autoptr (GError) error = NULL;
  g_autoptr (GVariant) old_size = mesh_settings_get (settings, "ConsoleFontSize");
  GVariant *value = old_size && g_variant_is_of_type (old_size, G_VARIANT_TYPE_INT64) ?
    g_variant_new_int64 (size) : g_variant_new_int32 (size);
  g_autoptr (GVariant) owned = g_variant_ref_sink (value);
  if (!write_setting (settings, "ConsoleFont", g_variant_new_string (family ? family : ""), &error) ||
      !mesh_settings_set (settings, "ConsoleFontSize", owned, &error))
    show_error (page, mesh_tr ("Error"), error);
  update_console (page);
}

static void
update_choice (MeshThemeManager *themes, GtkWidget *widget)
{
  Appearance *page = appearance (widget);
  const gchar *theme = mesh_theme_manager_choice (themes, MESH_THEME_COLORS);
  const gchar *icons = mesh_theme_manager_choice (themes, MESH_THEME_ICONS);
  GdkRGBA colors[MESH_THEME_COLOR_COUNT], system;
  mesh_theme_manager_palette (themes, theme, colors);
  mesh_theme_manager_system_accent (themes, &system);
  mesh_theme_selection_widget_set_choice (page->lists[MESH_THEME_COLORS], theme,
    mesh_theme_manager_accent_source (themes), &colors[MESH_THEME_HIGHLIGHT], &system, mesh_theme_manager_custom_accent (themes));
  mesh_theme_rows_set_selected (page->lists[MESH_THEME_ICONS], icons);
  if (page->setup)
    return;
  const MeshThemeEntry *entries[] = { mesh_theme_manager_entry (themes, MESH_THEME_COLORS, theme),
                                      mesh_theme_manager_entry (themes, MESH_THEME_ICONS, icons) };
  for (guint i = 0; i < G_N_ELEMENTS (entries); ++i)
    {
      gboolean custom = entries[i] && !entries[i]->built_in;
      gtk_widget_set_sensitive (page->exports[i], custom);
      gtk_widget_set_sensitive (page->deletes[i], custom);
    }
  gtk_widget_set_sensitive (page->edit, entries[MESH_THEME_COLORS] && !entries[MESH_THEME_COLORS]->error);
  update_console (page);
}

static GtkWidget *
entry_preview (Appearance *page, MeshThemeKind kind, const MeshThemeEntry *entry)
{
  if (entry->error)
    return NULL;
  if (kind == MESH_THEME_COLORS)
    {
      GdkRGBA colors[MESH_THEME_COLOR_COUNT];
      mesh_theme_manager_palette (page->themes, entry->id, colors);
      MeshThemePreviewPalette palette = mesh_theme_preview_palette (colors);
      return mesh_theme_preview_new (&palette);
    }
  const gchar *const names[] = { "new", "viewfolder", "settings", "help", "checkupdate", "news" };
  GdkPaintable *samples[G_N_ELEMENTS (names)] = { NULL };
  g_autoptr (GtkIconTheme) theme = mesh_theme_manager_icons_for (page->themes, entry->id);
  for (guint i = 0; theme && i < G_N_ELEMENTS (samples); ++i)
    if (gtk_icon_theme_has_icon (theme, names[i]))
      samples[i] = GDK_PAINTABLE (gtk_icon_theme_lookup_icon (theme, names[i], NULL, 24,
        gtk_widget_get_scale_factor (page->widget), gtk_widget_get_direction (page->widget), 0));
  GtkWidget *preview = mesh_icon_theme_selection_widget_preview (samples, G_N_ELEMENTS (samples));
  for (guint i = 0; i < G_N_ELEMENTS (samples); ++i)
    g_clear_object (&samples[i]);
  return preview;
}

static void
update_entries (MeshThemeManager *themes, GtkWidget *widget)
{
  Appearance *page = appearance (widget);
  for (guint kind = 0; kind < 2; ++kind)
    {
      const GPtrArray *entries = mesh_theme_manager_entries (themes, kind);
      g_autofree MeshThemeRowSpec *rows = g_new0 (MeshThemeRowSpec, entries->len);
      for (guint i = 0; i < entries->len; ++i)
        {
          const MeshThemeEntry *entry = entries->pdata[i];
          rows[i] = (MeshThemeRowSpec){
            entry->id, entry->title, entry->details, entry_preview (page, kind, entry), !entry->error
          };
        }
      if (kind == MESH_THEME_COLORS)
        mesh_theme_selection_widget_set_entries (page->lists[kind], rows, entries->len);
      else
        mesh_theme_rows_set_entries (page->lists[kind], rows, entries->len);
    }
  update_choice (themes, widget);
}

static void
color_chosen (GtkWidget *widget, const gchar *id, MeshThemeAccentSource source, const GdkRGBA *color, gpointer data)
{
  (void) widget;
  Appearance *page = data;
  g_autoptr (GError) error = NULL;
  if (page->setup)
    mesh_theme_manager_preview (page->themes, id, source, color);
  else if (!mesh_theme_manager_choose (page->themes, id, source, color, &error))
    update_choice (page->themes, page->widget);
  show_error (page, mesh_tr ("Error"), error);
}

static void
icons_chosen (GtkWidget *widget, const gchar *id, gpointer data)
{
  (void) widget;
  Appearance *page = data;
  g_autoptr (GError) error = NULL;
  if (!mesh_theme_manager_choose_icons (page->themes, id, &error))
    update_choice (page->themes, page->widget);
  show_error (page, mesh_tr ("Error"), error);
}

static void
accent_selected (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) source;
  g_autoptr (GtkWidget) widget = data;
  Appearance *page = appearance (widget);
  g_autofree GdkRGBA *color = mesh_accent_color_dialog_finish (result, NULL);
  if (color && is_open (page))
    mesh_theme_selection_widget_commit_custom (page->lists[MESH_THEME_COLORS], color);
}

static void
pick_accent (GtkWidget *widget, const GdkRGBA *color, const GdkRGBA *system, gpointer data)
{
  (void) widget;
  Appearance *page = data;
  mesh_accent_color_dialog_choose (page->widget, mesh_tr_context ("AppearancePage|", "Custom accent color"), color, system, NULL, 0,
                                  NULL, NULL, NULL, NULL, accent_selected, g_object_ref (page->widget));
}

static void
select_theme (Appearance *page, MeshThemeKind kind, const gchar *id)
{
  if (kind == MESH_THEME_COLORS)
    color_chosen (NULL, id, mesh_theme_manager_accent_source (page->themes), NULL, page);
  else
    icons_chosen (NULL, id, page);
  gtk_stack_set_visible_child_name (GTK_STACK (page->tabs), tab_ids[kind]);
}

static void
editor_destroyed (GtkWindow *editor, GtkWidget *widget)
{
  Appearance *page = appearance (widget);
  const gchar *id = mesh_theme_editor_dialog_saved_id (editor);
  if (id && is_open (page))
    {
      mesh_theme_manager_rescan (page->themes);
      select_theme (page, MESH_THEME_COLORS, id);
    }
}

static void
edit_theme (Appearance *page, const MeshThemeEntry *entry)
{
  g_autoptr (MeshThemeData) data = mesh_theme_manager_editor_data (page->themes, entry->id);
  if (!data)
    return;
  const GPtrArray *entries = mesh_theme_manager_entries (page->themes, MESH_THEME_COLORS);
  g_autoptr (GPtrArray) reserved = g_ptr_array_new ();
  for (guint i = 0; i < entries->len; ++i)
    {
      const MeshThemeEntry *row = entries->pdata[i];
      if (row->built_in)
        g_ptr_array_add (reserved, row->id);
    }
  g_ptr_array_add (reserved, NULL);
  g_autofree gchar *font = setting_string (page_settings (page->widget), "ConsoleFont");
  GtkWindow *editor = mesh_theme_editor_dialog_new (parent_window (page),
    mesh_theme_manager_folder (page->themes, MESH_THEME_COLORS), entry->built_in ? NULL : entry->id,
    entry->folder, data, (const gchar *const *) reserved->pdata, font, adw_spin_row_get_value (page->font_size));
  g_signal_connect_object (editor, "destroy", G_CALLBACK (editor_destroyed), page->widget, 0);
  gtk_window_present (editor);
}

static gboolean
confirm_answer (GObject *source, GAsyncResult *result, Appearance *page)
{
  return g_strcmp0 (adw_alert_dialog_choose_finish (ADW_ALERT_DIALOG (source), result), "yes") == 0 && is_open (page);
}

static void
confirm (Appearance *page, const gchar *title, const gchar *body, const gchar *action,
         GAsyncReadyCallback callback, ThemeFile *file)
{
  AdwAlertDialog *dialog = mesh_custom_message_box_new (title, body, FALSE);
  adw_alert_dialog_add_responses (dialog, "no", mesh_tr ("Cancel"), "yes", action, NULL);
  adw_alert_dialog_set_default_response (dialog, "no");
  adw_alert_dialog_set_close_response (dialog, "no");
  adw_alert_dialog_set_response_appearance (dialog, "yes", ADW_RESPONSE_DESTRUCTIVE);
  adw_alert_dialog_choose (dialog, page->widget, NULL, callback, file);
}

static void
delete_answered (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (ThemeFile) file = data;
  Appearance *page = appearance (file->page);
  if (!confirm_answer (source, result, page))
    return;
  g_autoptr (GError) error = NULL;
  gboolean selected = g_strcmp0 (mesh_theme_manager_choice (page->themes, file->kind), file->id) == 0;
  if (!mesh_fs_remove (file->path, &error))
    show_error (page, mesh_tr_context ("AppearancePage|", "Theme not deleted"), error);
  mesh_theme_manager_rescan (page->themes);
  if (selected && !mesh_theme_manager_entry (page->themes, file->kind, file->id))
    select_theme (page, file->kind, file->kind == MESH_THEME_COLORS ? "system" : "pe_colored");
}

static void
export_chosen (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (ThemeFile) file = data;
  Appearance *page = appearance (file->page);
  g_autoptr (GError) error = NULL;
  g_autoptr (GFile) target = gtk_file_dialog_save_finish (GTK_FILE_DIALOG (source), result, &error);
  if (target && is_open (page))
    {
      g_autofree gchar *path = g_file_get_path (target);
      if (path && !mesh_theme_archive_export (file->path, path, &error))
        show_error (page, mesh_tr_context ("AppearancePage|", "Theme not exported"), error);
    }
}

static void
import_failure (Appearance *page, const gchar *path, const gchar *message)
{
  g_autofree gchar *name = g_path_get_basename (path);
  g_autofree gchar *body = mesh_tr_format ("AppearancePage|", "%1 can't be imported as a theme.\n\n%2",
                                          (const gchar *[]){ name, message, NULL });
  mesh_custom_message_box_show (page->widget, mesh_tr_context ("AppearancePage|", "Theme not imported"), body);
}

static void
install_theme (Appearance *page, ThemeFile *file, gboolean replace)
{
  g_autoptr (GError) error = NULL;
  if (!mesh_theme_archive_install (file->path, file->archive, mesh_theme_manager_folder (page->themes, file->kind), replace, &error))
    {
      import_failure (page, file->path, error->message);
      return;
    }
  mesh_theme_manager_rescan (page->themes);
  const MeshThemeEntry *entry = mesh_theme_manager_entry (page->themes, file->kind, file->id);
  if (entry && !entry->error)
    select_theme (page, file->kind, file->id);
}

static void
replace_answered (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (ThemeFile) file = data;
  Appearance *page = appearance (file->page);
  if (confirm_answer (source, result, page))
    install_theme (page, file, TRUE);
}

static void
import_zip (Appearance *page, const gchar *path)
{
  g_autoptr (GError) error = NULL;
  g_autoptr (MeshThemeArchive) archive = mesh_theme_archive_inspect (path, &error);
  if (!archive)
    {
      import_failure (page, path, error->message);
      return;
    }
  const MeshThemeEntry *entry = mesh_theme_manager_entry (page->themes, archive->kind, archive->id);
  if (entry && entry->built_in)
    {
      g_autofree gchar *reason = mesh_tr_format ("AppearancePage|",
        "It is named \"%1\", like a built-in theme. Rename the zip file or its folder.", (const gchar *[]){archive->id, NULL});
      import_failure (page, path, reason);
      return;
    }
  g_autoptr (ThemeFile) file = theme_file_new (page, archive->kind, archive->id);
  file->path = g_strdup (path);
  file->archive = g_steal_pointer (&archive);
  g_autofree gchar *destination = g_build_filename (mesh_theme_manager_folder (page->themes, file->kind), file->id, NULL);
  if (g_file_test (destination, G_FILE_TEST_EXISTS) || g_file_test (destination, G_FILE_TEST_IS_SYMLINK))
    {
      const gchar *name = entry ? entry->title : file->id;
      g_autofree gchar *body = mesh_tr_format ("AppearancePage|", g_str_equal (name, file->id) ?
        "There already is a theme in the folder \"%1\". Replace it with the imported one?" :
        "There already is a theme in the folder \"%1\": %2. Replace it with the imported one?",
        (const gchar *[]){file->id, name, NULL});
      confirm (page, mesh_tr_context ("AppearancePage|", "Replace theme?"), body, mesh_tr ("Replace"), replace_answered, g_steal_pointer (&file));
    }
  else
    install_theme (page, file, FALSE);
}

static void
import_file (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (GtkWidget) widget = data;
  g_autoptr (GFile) file = gtk_file_dialog_open_finish (GTK_FILE_DIALOG (source), result, NULL);
  g_autofree gchar *path = file ? g_file_get_path (file) : NULL;
  if (path && is_open (appearance (widget)))
    import_zip (appearance (widget), path);
}

static gboolean
drop_theme (GtkDropTarget *target, const GValue *value, double x, double y, Appearance *page)
{
  (void) target;
  (void) x;
  (void) y;
  GdkFileList *files = g_value_get_boxed (value);
  GSList *items = gdk_file_list_get_files (files);
  g_autofree gchar *path = items && !items->next ? g_file_get_path (items->data) : NULL;
  g_autofree gchar *lower = path ? g_ascii_strdown (path, -1) : NULL;
  if (!lower || !g_str_has_suffix (lower, ".zip"))
    return FALSE;
  import_zip (page, path);
  return TRUE;
}

static GtkFileDialog *
zip_dialog (const gchar *title)
{
  GtkFileDialog *dialog = gtk_file_dialog_new ();
  g_autoptr (GListStore) filters = g_list_store_new (GTK_TYPE_FILE_FILTER);
  g_autoptr (GtkFileFilter) filter = gtk_file_filter_new ();
  gtk_file_filter_set_name (filter, mesh_tr_context ("AppearancePage|", "Theme zip files (*.zip)"));
  gtk_file_filter_add_suffix (filter, "zip");
  g_list_store_append (filters, filter);
  gtk_file_dialog_set_filters (dialog, G_LIST_MODEL (filters));
  gtk_file_dialog_set_title (dialog, title);
  return dialog;
}

static void
perform_action (Appearance *page, MeshThemeKind kind, const gchar *id, ThemeAction action)
{
  const MeshThemeEntry *entry = id ? mesh_theme_manager_entry (page->themes, kind, id) : NULL;
  switch (action)
    {
    case IMPORT:
      {
        g_autoptr (GtkFileDialog) dialog = zip_dialog (mesh_tr_context ("AppearancePage|", "Import a theme"));
        gtk_file_dialog_open (dialog, parent_window (page), NULL, import_file, g_object_ref (page->widget));
        break;
      }
    case OPEN_FOLDER:
      {
        const gchar *path = entry && entry->folder ? entry->folder : mesh_theme_manager_folder (page->themes, kind);
        g_autoptr (GError) error = NULL;
        if (!mesh_desktop_open_directory (path, &error))
          show_error (page, mesh_tr ("Error"), error);
        break;
      }
    case EDIT:
      if (entry && !entry->error)
        edit_theme (page, entry);
      break;
    case EXPORT:
      if (entry && !entry->built_in)
        {
          ThemeFile *file = theme_file_new (page, kind, id);
          file->path = g_strdup (entry->folder);
          g_autoptr (GtkFileDialog) dialog = zip_dialog (mesh_tr_context ("AppearancePage|", "Export the theme"));
          g_autofree gchar *filename = g_strconcat (id, ".zip", NULL);
          gtk_file_dialog_set_initial_name (dialog, filename);
          gtk_file_dialog_save (dialog, parent_window (page), NULL, export_chosen, file);
        }
      break;
    case DELETE:
      if (entry && !entry->built_in)
        {
          ThemeFile *file = theme_file_new (page, kind, id);
          file->path = g_strdup (entry->folder);
          g_autofree gchar *body = mesh_tr_format ("AppearancePage|",
            "Delete the theme \"%1\"? Its folder is deleted with everything in it:\n%2",
            (const gchar *[]){entry->title, entry->folder, NULL});
          confirm (page, mesh_tr_context ("AppearancePage|", "Delete theme?"), body, mesh_tr_context ("AppearancePage|", "Delete"), delete_answered, file);
        }
      break;
    }
}

static void
action_clicked (GtkButton *button, Appearance *page)
{
  MeshThemeKind kind = GPOINTER_TO_UINT (g_object_get_data (G_OBJECT (button), "theme-kind"));
  ThemeAction action = GPOINTER_TO_UINT (g_object_get_data (G_OBJECT (button), "theme-action"));
  const gchar *id = g_object_get_data (G_OBJECT (button), "theme-id");
  GtkPopover *popover = g_object_get_data (G_OBJECT (button), "theme-popover");
  if (id || popover)
    {
      g_autofree gchar *copy = g_strdup (id);
      gtk_popover_popdown (popover);
      perform_action (page, kind, copy, action);
    }
  else
    perform_action (page, kind, action == OPEN_FOLDER ? NULL : mesh_theme_manager_choice (page->themes, kind), action);
}

static GtkWidget *
action_button (Appearance *page, MeshThemeKind kind, ThemeAction action, const gchar *label)
{
  GtkWidget *button = gtk_button_new_with_label (label);
  g_object_set_data (G_OBJECT (button), "theme-kind", GUINT_TO_POINTER (kind));
  g_object_set_data (G_OBJECT (button), "theme-action", GUINT_TO_POINTER (action));
  g_signal_connect (button, "clicked", G_CALLBACK (action_clicked), page);
  return button;
}

static void
row_menu (GtkWidget *widget, const gchar *id, GtkWidget *anchor, const GdkRectangle *where, gpointer data)
{
  Appearance *page = data;
  MeshThemeKind kind = widget == page->lists[MESH_THEME_ICONS] ? MESH_THEME_ICONS : MESH_THEME_COLORS;
  const MeshThemeEntry *entry = mesh_theme_manager_entry (page->themes, kind, id);
  if (!entry)
    return;
  GtkWidget *menu = gtk_popover_new ();
  GtkWidget *box = gtk_box_new (GTK_ORIENTATION_VERTICAL, 3);
  gtk_popover_set_child (GTK_POPOVER (menu), box);
  const struct { ThemeAction action; const gchar *label; gboolean show; } actions[] = {
    { EDIT, mesh_tr_context ("AppearancePage|", "Edit..."), kind == MESH_THEME_COLORS && !entry->error },
    { OPEN_FOLDER, entry->built_in ? (kind == MESH_THEME_COLORS ? mesh_tr_context ("AppearancePage|", "Open themes folder") : mesh_tr_context ("AppearancePage|", "Open icon themes folder")) : mesh_tr_context ("AppearancePage|", "Open folder"), TRUE },
    { EXPORT, mesh_tr_context ("AppearancePage|", "Export..."), !entry->built_in },
    { DELETE, mesh_tr_context ("AppearancePage|", "Delete"), !entry->built_in },
  };
  for (guint i = 0; i < G_N_ELEMENTS (actions); ++i)
    if (actions[i].show)
      {
        GtkWidget *button = action_button (page, kind, actions[i].action, actions[i].label);
        gtk_widget_add_css_class (button, "flat");
        g_object_set_data_full (G_OBJECT (button), "theme-id", g_strdup (id), g_free);
        g_object_set_data (G_OBJECT (button), "theme-popover", menu);
        gtk_box_append (GTK_BOX (box), button);
      }
  gtk_widget_set_parent (menu, anchor);
  gtk_popover_set_pointing_to (GTK_POPOVER (menu), where);
  g_signal_connect (menu, "closed", G_CALLBACK (gtk_widget_unparent), NULL);
  gtk_popover_popup (GTK_POPOVER (menu));
}

static GtkWidget *
list_tab (Appearance *page, MeshThemeKind kind)
{
  GtkWidget *tab = gtk_box_new (GTK_ORIENTATION_VERTICAL, 12);
  GtkWidget *scroller = gtk_scrolled_window_new ();
  gtk_scrolled_window_set_policy (GTK_SCROLLED_WINDOW (scroller), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
  gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (scroller), page->lists[kind]);
  gtk_widget_set_vexpand (scroller, TRUE);
  gtk_box_append (GTK_BOX (tab), scroller);

  if (page->setup)
    return tab;

  GtkWidget *bar = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 6);
  GtkWidget *import = action_button (page, kind, IMPORT, mesh_tr_context ("AppearancePage|", "Import..."));
  gtk_widget_set_tooltip_text (import, mesh_tr_context ("AppearancePage|", "Add a theme or an icon theme from a zip file. Zip files can also be dropped here."));
  gtk_box_append (GTK_BOX (bar), import);
  gtk_box_append (GTK_BOX (bar), action_button (page, kind, OPEN_FOLDER, mesh_tr_context ("AppearancePage|", "Open folder")));
  GtkWidget *spacer = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 0);
  gtk_widget_set_hexpand (spacer, TRUE);
  gtk_box_append (GTK_BOX (bar), spacer);
  if (kind == MESH_THEME_COLORS)
    {
      page->edit = action_button (page, kind, EDIT, mesh_tr_context ("AppearancePage|", "Edit..."));
      gtk_widget_set_tooltip_text (page->edit, mesh_tr_context ("AppearancePage|", "Change the chosen theme's colors, or make a theme of your own from them"));
      gtk_box_append (GTK_BOX (bar), page->edit);
    }
  page->exports[kind] = action_button (page, kind, EXPORT, mesh_tr_context ("AppearancePage|", "Export..."));
  page->deletes[kind] = action_button (page, kind, DELETE, mesh_tr_context ("AppearancePage|", "Delete"));
  gtk_box_append (GTK_BOX (bar), page->exports[kind]);
  gtk_box_append (GTK_BOX (bar), page->deletes[kind]);
  gtk_box_append (GTK_BOX (tab), bar);
  return tab;
}

static GtkWidget *
console_tab (Appearance *page, MeshSettings *settings)
{
  GtkWidget *tab = gtk_box_new (GTK_ORIENTATION_VERTICAL, 12);
  AdwPreferencesGroup *group = ADW_PREFERENCES_GROUP (adw_preferences_group_new ());
  gtk_box_append (GTK_BOX (tab), GTK_WIDGET (group));
  GtkWidget *row = adw_action_row_new ();
  adw_preferences_row_set_title (ADW_PREFERENCES_ROW (row), mesh_tr_context ("AppearancePage|", "Font"));
  page->font = GTK_FONT_DIALOG_BUTTON (gtk_font_dialog_button_new (gtk_font_dialog_new ()));
  gtk_font_dialog_button_set_level (page->font, GTK_FONT_LEVEL_FAMILY);
  g_autofree gchar *font = setting_string (settings, "ConsoleFont");
  g_autoptr (PangoFontDescription) description = pango_font_description_new ();
  pango_font_description_set_family (description, *font ? font : "Monospace");
  gtk_font_dialog_button_set_font_desc (page->font, description);
  adw_action_row_add_suffix (ADW_ACTION_ROW (row), GTK_WIDGET (page->font));
  adw_preferences_group_add (group, row);
  gint size = setting_integer (settings, "ConsoleFontSize");
  page->font_size = ADW_SPIN_ROW (page_spin (group, mesh_tr_context ("AppearancePage|", "Font size"), 5, 16, size ? size : 11));
  page->console = mesh_console_preview_new ();
  gtk_widget_set_vexpand (page->console, TRUE);
  gtk_box_append (GTK_BOX (tab), page->console);
  g_signal_connect (page->font, "notify::font-desc", G_CALLBACK (font_changed), page);
  g_signal_connect (page->font_size, "notify::value", G_CALLBACK (font_changed), page);
  return tab;
}

GtkWidget *
mesh_appearance_selection_new (MeshSettings *settings, MeshThemeManager *manager, gboolean setup)
{
  GtkWidget *widget = gtk_box_new (GTK_ORIENTATION_VERTICAL, 12);
  Appearance *page = g_new0 (Appearance, 1);
  page->widget = widget;
  page->setup = setup;
  page->themes = g_object_ref (manager);
  g_object_set_data_full (G_OBJECT (widget), "mesh-appearance", page, appearance_free);
  page_set_settings (widget, settings);

  page->tabs = gtk_stack_new ();
  GtkWidget *switcher = gtk_stack_switcher_new ();
  gtk_stack_switcher_set_stack (GTK_STACK_SWITCHER (switcher), GTK_STACK (page->tabs));
  gtk_widget_set_halign (switcher, GTK_ALIGN_CENTER);
  gtk_box_append (GTK_BOX (widget), switcher);
  gtk_box_append (GTK_BOX (widget), page->tabs);
  gtk_widget_set_vexpand (page->tabs, TRUE);

  page->lists[MESH_THEME_COLORS] = mesh_theme_selection_widget_new ();
  page->lists[MESH_THEME_ICONS] = mesh_icon_theme_selection_widget_new ();
  mesh_theme_selection_widget_set_callbacks (page->lists[MESH_THEME_COLORS], color_chosen, pick_accent, setup ? NULL : row_menu, page);
  mesh_theme_rows_set_callbacks (page->lists[MESH_THEME_ICONS], icons_chosen, setup ? NULL : row_menu, page);
  gtk_stack_add_titled (GTK_STACK (page->tabs), list_tab (page, MESH_THEME_COLORS), tab_ids[MESH_THEME_COLORS], mesh_tr_context ("AppearancePage|", "Theme"));
  gtk_stack_add_titled (GTK_STACK (page->tabs), list_tab (page, MESH_THEME_ICONS), tab_ids[MESH_THEME_ICONS], mesh_tr_context ("AppearancePage|", "Icons"));
  if (!setup)
    {
      gtk_stack_add_titled (GTK_STACK (page->tabs), console_tab (page, settings), "console", mesh_tr_context ("AppearancePage|", "Console"));
      GtkDropTarget *drop = gtk_drop_target_new (GDK_TYPE_FILE_LIST, GDK_ACTION_COPY);
      g_signal_connect (drop, "drop", G_CALLBACK (drop_theme), page);
      gtk_widget_add_controller (widget, GTK_EVENT_CONTROLLER (drop));
    }
  g_signal_connect_object (manager, "entries-changed", G_CALLBACK (update_entries), widget, 0);
  g_signal_connect_object (manager, "system-changed", G_CALLBACK (update_entries), widget, 0);
  g_signal_connect_object (manager, "applied", G_CALLBACK (update_choice), widget, 0);
  update_entries (manager, widget);
  return widget;
}

MeshPageSpec
mesh_appearance_page_new (MeshSettings *settings, MeshThemeManager *manager)
{
  GtkWidget *widget = mesh_appearance_selection_new (settings, manager, FALSE);
  return (MeshPageSpec){ .id = "appearance-settings", .title = mesh_tr_context ("AppearancePage|", "Appearance"), .help = "Launcher-settings", .content = widget };
}
