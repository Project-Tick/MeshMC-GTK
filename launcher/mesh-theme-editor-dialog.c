#include "mesh-desktop-services.h"
#include "mesh-dialogs.h"
#include "mesh-theme.h"

typedef struct
{
  MeshThemeData *theme;
  gchar *description;
  gboolean name_edit;
} ThemeChange;

typedef struct
{
  GtkWindow *window;
  GtkEditable *name;
  GtkWidget *sample, *console, *save;
  GtkWidget *undo, *redo;
  GtkMenuButton *undo_menu, *redo_menu;
  GtkWidget *roles[MESH_THEME_BRIGHT_TEXT];
  GtkWidget *logs[7], *resets[7];
  GtkCssProvider *console_css;
  gchar *folder, *id, *copy_from, *saved, *font;
  gint font_size;
  GStrv reserved;
  GPtrArray *history;
  guint position;
  gboolean updating, discard_pending;
  GSimpleAction *history_action;
} ThemeEditor;

typedef struct
{
  GtkWidget *edits[3], *preview;
  GdkRGBA colors[3];
} QuickSetup;

typedef struct
{
  GtkWindow *owner;
  AdwAlertDialog *quick;
  guint index;
  gboolean log;
} ColorPick;

static const gchar *const role_labels[] = {
  mesh_tr_context_noop ("ThemeEditorDialog|", "Window background"),
  mesh_tr_context_noop ("ThemeEditorDialog|", "Window text"),
  mesh_tr_context_noop ("ThemeEditorDialog|", "Field and list background"),
  mesh_tr_context_noop ("ThemeEditorDialog|", "Alternate list rows"),
  mesh_tr_context_noop ("ThemeEditorDialog|", "Field and list text"),
  mesh_tr_context_noop ("ThemeEditorDialog|", "Button background"),
  mesh_tr_context_noop ("ThemeEditorDialog|", "Button text"),
  mesh_tr_context_noop ("ThemeEditorDialog|", "Selection and accent"),
  mesh_tr_context_noop ("ThemeEditorDialog|", "Selected text"),
  mesh_tr_context_noop ("ThemeEditorDialog|", "Links"),
  mesh_tr_context_noop ("ThemeEditorDialog|", "Tooltip background"),
  mesh_tr_context_noop ("ThemeEditorDialog|", "Tooltip text"),
};

static const gchar *const log_labels[] = {
  mesh_tr_context_noop ("ThemeEditorDialog|", "Launcher messages"),
  mesh_tr_context_noop ("ThemeEditorDialog|", "Game messages"),
  mesh_tr_context_noop ("ThemeEditorDialog|", "Debug messages"),
  mesh_tr_context_noop ("ThemeEditorDialog|", "Warnings"),
  mesh_tr_context_noop ("ThemeEditorDialog|", "Errors"),
  mesh_tr_context_noop ("ThemeEditorDialog|", "Fatal errors"),
  mesh_tr_context_noop ("ThemeEditorDialog|", "Fatal error background"),
};

static const gchar *const quick_labels[] = { mesh_tr_context_noop ("ThemeEditorDialog|", "Background"), mesh_tr_context_noop ("ThemeEditorDialog|", "Text"), mesh_tr_context_noop ("ThemeEditorDialog|", "Accent") };

static ThemeEditor *
editor_for (GtkWindow *window)
{
  return g_object_get_data (G_OBJECT (window), "mesh-theme-editor");
}

static ThemeChange *
change_at (ThemeEditor *view, guint index)
{
  return g_ptr_array_index (view->history, index);
}

static const MeshThemeData *
current_theme (ThemeEditor *view)
{
  return change_at (view, view->position)->theme;
}

static void
free_change (gpointer data)
{
  ThemeChange *change = data;
  mesh_theme_data_free (change->theme);
  g_free (change->description);
  g_free (change);
}

static void
free_editor (gpointer data)
{
  ThemeEditor *view = data;
  g_ptr_array_unref (view->history);
  g_strfreev (view->reserved);
  g_free (view->folder);
  g_free (view->id);
  g_free (view->copy_from);
  g_free (view->saved);
  g_free (view->font);
  g_object_unref (view->console_css);
  g_object_unref (view->history_action);
  g_free (view);
}

static MeshColor
to_color (GdkRGBA color)
{
  return (MeshColor){ color.red, color.green, color.blue, color.alpha };
}

static GdkRGBA
default_log_color (guint index, const GdkRGBA colors[MESH_THEME_COLOR_COUNT])
{
  static const gchar *const defaults[] = { "purple", NULL, "green", "orange", "red", "red", "black" };
  GdkRGBA color = colors[MESH_THEME_TEXT];
  if (defaults[index])
    gdk_rgba_parse (&color, defaults[index]);
  if (index == 6 || index == 1)
    return color;
  MeshColor back = index == 5 ? (MeshColor){ 0, 0, 0, 1 } : to_color (colors[MESH_THEME_BASE]);
  MeshColor readable = mesh_color_readable (to_color (color), back, 4.5);
  return (GdkRGBA){ readable.red, readable.green, readable.blue, readable.alpha };
}

static void
show_samples (ThemeEditor *view, const MeshThemeData *theme)
{
  GdkRGBA colors[MESH_THEME_COLOR_COUNT];
  mesh_theme_effective_colors (theme, colors);
  MeshThemePreviewPalette palette = mesh_theme_preview_palette (colors);
  MeshColor tooltip = to_color (colors[MESH_THEME_TOOLTIP_BASE]), tooltip_text = to_color (colors[MESH_THEME_TOOLTIP_TEXT]);
  mesh_theme_sample_widget_set_palette (view->sample, &palette, &tooltip, &tooltip_text);
  g_autofree gchar *base = gdk_rgba_to_string (&colors[MESH_THEME_BASE]);
  g_autofree gchar *text = gdk_rgba_to_string (&colors[MESH_THEME_TEXT]);
  g_autofree gchar *css = g_strdup_printf ("textview, textview text { background-color: %s; color: %s; }", base, text);
  gtk_css_provider_load_from_string (view->console_css, css);
  mesh_log_view_set_palette (view->console, &colors[MESH_THEME_BASE]);
  mesh_log_view_set_style (view->console, view->font, view->font_size, theme->logs);
}

static void
append_history_item (GMenu *menu, const gchar *label, guint position)
{
  g_autoptr (GMenuItem) item = g_menu_item_new (label, NULL);
  g_menu_item_set_action_and_target (item, "theme-editor.history", "u", position);
  g_menu_append_item (menu, item);
}

static void
update_history (ThemeEditor *view)
{
  const gboolean can_undo = view->position > 0;
  const gboolean can_redo = view->position + 1 < view->history->len;
  gtk_widget_set_sensitive (view->undo, can_undo);
  gtk_widget_set_sensitive (view->redo, can_redo);
  gtk_widget_set_sensitive (GTK_WIDGET (view->undo_menu), can_undo);
  gtk_widget_set_sensitive (GTK_WIDGET (view->redo_menu), can_redo);
  g_autoptr (GMenu) undo = g_menu_new ();
  g_autoptr (GMenu) redo = g_menu_new ();
  for (guint i = view->position; i > 0; --i)
    append_history_item (undo, change_at (view, i)->description, i - 1);
  for (guint i = view->position + 1; i < view->history->len; ++i)
    append_history_item (redo, change_at (view, i)->description, i);
  gtk_menu_button_set_menu_model (view->undo_menu, G_MENU_MODEL (undo));
  gtk_menu_button_set_menu_model (view->redo_menu, G_MENU_MODEL (redo));
}

static void
update_controls (ThemeEditor *view)
{
  const MeshThemeData *theme = current_theme (view);
  GdkRGBA colors[MESH_THEME_COLOR_COUNT];
  mesh_theme_effective_colors (theme, colors);
  g_autofree gchar *typed = g_strstrip (g_strdup (gtk_editable_get_text (view->name)));
  view->updating = TRUE;
  if (g_strcmp0 (typed, theme->name) != 0)
    gtk_editable_set_text (view->name, theme->name);
  for (guint i = 0; i < G_N_ELEMENTS (view->roles); ++i)
    mesh_color_edit_set_color (view->roles[i], &colors[i], NULL);
  const gchar *const *levels = mesh_theme_log_levels ();
  for (guint i = 0; i < G_N_ELEMENTS (view->logs); ++i)
    {
      const GdkRGBA *override = g_hash_table_lookup (theme->logs, levels[i]);
      GdkRGBA fallback = default_log_color (i, colors);
      mesh_color_edit_set_color (view->logs[i], override, &fallback);
      gtk_widget_set_sensitive (view->resets[i], override != NULL);
    }
  gtk_widget_set_sensitive (view->save, view->id && *view->id && *theme->name);
  view->updating = FALSE;
  show_samples (view, theme);
  update_history (view);
}

static void
record_change (ThemeEditor *view, MeshThemeData *theme, const gchar *description, gboolean name_edit)
{
  gboolean merge = name_edit && view->position > 0 && view->position + 1 == view->history->len &&
                   change_at (view, view->position)->name_edit;
  ThemeChange *entry = g_new0 (ThemeChange, 1);
  entry->theme = theme;
  entry->description = g_strdup (description);
  entry->name_edit = name_edit;
  g_ptr_array_set_size (view->history, view->position + (merge ? 0 : 1));
  g_ptr_array_add (view->history, entry);
  view->position = view->history->len - 1;
  update_controls (view);
}

static void
name_changed (GtkEditable *name, ThemeEditor *view)
{
  if (view->updating)
    return;
  const MeshThemeData *previous = current_theme (view);
  g_autofree gchar *text = g_strstrip (g_strdup (gtk_editable_get_text (name)));
  if (g_strcmp0 (text, previous->name) == 0)
    return;
  MeshThemeData *theme = mesh_theme_data_copy (previous);
  g_free (theme->name);
  theme->name = g_steal_pointer (&text);
  record_change (view, theme, mesh_tr_context ("ThemeEditorDialog|", "Name"), TRUE);
}

static gboolean
abandon_typing (ThemeEditor *view)
{
  gboolean abandoned = FALSE;
  for (guint i = 0; i < G_N_ELEMENTS (view->roles); ++i)
    abandoned |= mesh_color_edit_abandon (view->roles[i]);
  for (guint i = 0; i < G_N_ELEMENTS (view->logs); ++i)
    abandoned |= mesh_color_edit_abandon (view->logs[i]);
  return abandoned;
}

static void
go_to (ThemeEditor *view, guint position, gboolean undo)
{
  if (abandon_typing (view) && undo)
    return;
  if (position >= view->history->len)
    return;
  view->position = position;
  update_controls (view);
}

static void
history_selected (GSimpleAction *action, GVariant *target, ThemeEditor *view)
{
  (void) action;
  guint position = g_variant_get_uint32 (target);
  go_to (view, position, position < view->position);
}

static void
history_clicked (GtkButton *button, ThemeEditor *view)
{
  gboolean undo = GTK_WIDGET (button) == view->undo;
  go_to (view, undo ? view->position - 1 : view->position + 1, undo);
}

static gboolean
history_key (GtkEventControllerKey *controller, guint key, guint code, GdkModifierType state, ThemeEditor *view)
{
  (void) controller;
  (void) code;
  if (!(state & (GDK_CONTROL_MASK | GDK_META_MASK)) || (state & GDK_ALT_MASK))
    return FALSE;
  key = gdk_keyval_to_lower (key);
  if (key != GDK_KEY_y && key != GDK_KEY_z)
    return FALSE;
  gboolean undo = key == GDK_KEY_z && !(state & GDK_SHIFT_MASK);
  go_to (view, undo ? view->position - 1 : view->position + 1, undo);
  return TRUE;
}

static void
set_role (MeshThemeData *theme, guint index, gboolean log, const GdkRGBA *color)
{
  if (log)
    {
      const gchar *level = mesh_theme_log_levels ()[index];
      if (color)
        g_hash_table_replace (theme->logs, g_strdup (level), gdk_rgba_copy (color));
      else
        g_hash_table_remove (theme->logs, level);
    }
  else
    {
      theme->colors[index] = *color;
      theme->set_colors |= 1u << index;
    }
}

static MeshThemeData *
derived_theme (ColorPick *pick, const GdkRGBA *color)
{
  MeshThemeData *theme = mesh_theme_data_copy (current_theme (editor_for (pick->owner)));
  if (pick->quick)
    {
      QuickSetup *quick = g_object_get_data (G_OBJECT (pick->quick), "mesh-theme-quick");
      GdkRGBA colors[3];
      memcpy (colors, quick->colors, sizeof colors);
      if (color)
        colors[pick->index] = *color;
      mesh_theme_quick_colors (theme, &colors[0], &colors[1], &colors[2]);
    }
  else if (color)
    set_role (theme, pick->index, pick->log, color);
  return theme;
}

static void
show_try (ColorPick *pick, const MeshThemeData *theme, MeshThemePreviewPalette *palette)
{
  GdkRGBA colors[MESH_THEME_COLOR_COUNT];
  mesh_theme_effective_colors (theme, colors);
  *palette = mesh_theme_preview_palette (colors);
  if (pick->quick)
    {
      QuickSetup *quick = g_object_get_data (G_OBJECT (pick->quick), "mesh-theme-quick");
      mesh_theme_preview_set_palette (quick->preview, palette);
    }
  show_samples (editor_for (pick->owner), theme);
}

static void
pick_preview (const GdkRGBA *color, MeshThemePreviewPalette *palette, gpointer data)
{
  ColorPick *pick = data;
  g_autoptr (MeshThemeData) theme = derived_theme (pick, color);
  show_try (pick, theme, palette);
}

static const gchar *
pick_title (const ColorPick *pick)
{
  return mesh_tr_context ("ThemeEditorDialog|", pick->quick ? quick_labels[pick->index] : pick->log ? log_labels[pick->index]
                                                                 : role_labels[pick->index]);
}

static void
commit_color (ColorPick *pick, const GdkRGBA *color)
{
  ThemeEditor *view = editor_for (pick->owner);
  if (pick->quick)
    {
      QuickSetup *quick = g_object_get_data (G_OBJECT (pick->quick), "mesh-theme-quick");
      quick->colors[pick->index] = *color;
      mesh_color_edit_set_color (quick->edits[pick->index], color, NULL);
      MeshThemePreviewPalette palette;
      pick_preview (NULL, &palette, pick);
      return;
    }
  record_change (view, derived_theme (pick, color), pick_title (pick), FALSE);
}

static void
pick_answered (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) source;
  ColorPick *pick = data;
  g_autoptr (GdkRGBA) color = mesh_accent_color_dialog_finish (result, NULL);
  if (gtk_widget_get_visible (GTK_WIDGET (pick->owner)))
    {
      if (color)
        commit_color (pick, color);
      else
        {
          MeshThemePreviewPalette palette;
          pick_preview (NULL, &palette, pick);
        }
    }
  g_clear_object (&pick->quick);
  g_object_unref (pick->owner);
  g_free (pick);
}

static void
open_picker (GtkWidget *widget, ColorPick *pick)
{
  ThemeEditor *view = editor_for (pick->owner);
  GdkRGBA colors[MESH_THEME_COLOR_COUNT], extra[MESH_THEME_COLOR_COUNT];
  mesh_theme_effective_colors (current_theme (view), colors);
  guint count = 0;
  for (guint i = 0; i < G_N_ELEMENTS (colors); ++i)
    {
      gboolean seen = FALSE;
      for (guint j = 0; j < count; ++j)
        seen |= gdk_rgba_equal (&extra[j], &colors[i]);
      if (!seen)
        extra[count++] = colors[i];
    }
  const GdkRGBA *initial = mesh_color_edit_color (widget);
  GdkRGBA fallback;
  if (!initial)
    {
      fallback = default_log_color (pick->index, colors);
      initial = &fallback;
    }
  ColorPick *pending = g_memdup2 (pick, sizeof *pick);
  g_object_ref (pending->owner);
  if (pending->quick)
    g_object_ref (pending->quick);
  mesh_accent_color_dialog_choose (pending->quick ? GTK_WIDGET (pending->quick) : GTK_WIDGET (pending->owner),
                                   pick_title (pick), initial, NULL, extra, count, pick_preview, pending, NULL, NULL,
                                   pick_answered, pending);
}

static void
color_edited (GtkWidget *widget, MeshColorEditEvent event, const GdkRGBA *color, gpointer data)
{
  ColorPick *pick = data;
  if (event == MESH_COLOR_EDIT_PICK)
    open_picker (widget, pick);
  else if (event == MESH_COLOR_EDIT_COMMITTED)
    commit_color (pick, color);
  else
    {
      MeshThemePreviewPalette palette;
      pick_preview (color, &palette, pick);
    }
}

static GtkWidget *
add_color (GtkGrid *grid, guint row, const gchar *title, const ColorPick *pick)
{
  GtkWidget *label = gtk_label_new (mesh_tr_context ("ThemeEditorDialog|", title));
  gtk_label_set_xalign (GTK_LABEL (label), 0);
  GtkWidget *edit = mesh_color_edit_new ();
  gtk_widget_set_hexpand (label, TRUE);
  gtk_accessible_update_relation (GTK_ACCESSIBLE (mesh_color_edit_entry (edit)),
                                  GTK_ACCESSIBLE_RELATION_LABELLED_BY, label, NULL, -1);
  gtk_grid_attach (grid, label, 0, row, 1, 1);
  gtk_grid_attach (grid, edit, 1, row, 1, 1);
  ColorPick *binding = g_memdup2 (pick, sizeof *pick);
  g_object_set_data_full (G_OBJECT (edit), "mesh-theme-color", binding, g_free);
  mesh_color_edit_set_changed (edit, color_edited, binding);
  return edit;
}

static void
reset_log (GtkButton *button, gpointer data)
{
  (void) button;
  ColorPick *pick = data;
  ThemeEditor *view = editor_for (pick->owner);
  MeshThemeData *theme = mesh_theme_data_copy (current_theme (view));
  set_role (theme, pick->index, TRUE, NULL);
  g_autofree gchar *label = mesh_tr_format ("ThemeEditorDialog|", "Reset %1", (const gchar *[]){ pick_title (pick), NULL });
  record_change (view, theme, label, FALSE);
}

static void
quick_answered (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (GtkWindow) window = data;
  ThemeEditor *view = editor_for (window);
  AdwAlertDialog *dialog = ADW_ALERT_DIALOG (source);
  QuickSetup *quick = g_object_get_data (G_OBJECT (dialog), "mesh-theme-quick");
  const gchar *response = adw_alert_dialog_choose_finish (dialog, result);
  if (g_strcmp0 (response, "ok") == 0)
    {
      MeshThemeData *theme = mesh_theme_data_copy (current_theme (view));
      mesh_theme_quick_colors (theme, &quick->colors[0], &quick->colors[1], &quick->colors[2]);
      record_change (view, theme, mesh_tr_context ("ThemeEditorDialog|", "Quick setup"), FALSE);
    }
  else
    show_samples (view, current_theme (view));
}

static void
quick_setup (GtkButton *button, ThemeEditor *view)
{
  (void) button;
  AdwAlertDialog *dialog = ADW_ALERT_DIALOG (adw_alert_dialog_new (mesh_tr_context ("ThemeEditorDialog|", "Quick setup"),
                                                                   mesh_tr_context ("ThemeEditorDialog|", "Every color of the theme follows from these three. OK sets them all, as one change you can undo.")));
  QuickSetup *quick = g_new0 (QuickSetup, 1);
  g_object_set_data_full (G_OBJECT (dialog), "mesh-theme-quick", quick, g_free);
  GdkRGBA current[MESH_THEME_COLOR_COUNT];
  mesh_theme_effective_colors (current_theme (view), current);
  quick->colors[0] = current[MESH_THEME_WINDOW];
  quick->colors[1] = current[MESH_THEME_WINDOW_TEXT];
  quick->colors[2] = current[MESH_THEME_HIGHLIGHT];
  GtkWidget *box = gtk_box_new (GTK_ORIENTATION_VERTICAL, 12);
  GtkGrid *grid = GTK_GRID (gtk_grid_new ());
  gtk_grid_set_column_spacing (grid, 6);
  gtk_grid_set_row_spacing (grid, 6);
  for (guint i = 0; i < 3; ++i)
    {
      ColorPick pick = { .owner = view->window, .quick = dialog, .index = i };
      quick->edits[i] = add_color (grid, i, quick_labels[i], &pick);
      mesh_color_edit_set_color (quick->edits[i], &quick->colors[i], NULL);
    }
  gtk_box_append (GTK_BOX (box), GTK_WIDGET (grid));
  MeshThemePreviewPalette palette = mesh_theme_preview_palette (current);
  quick->preview = mesh_theme_preview_new (&palette);
  gtk_widget_set_halign (quick->preview, GTK_ALIGN_CENTER);
  gtk_box_append (GTK_BOX (box), quick->preview);
  ColorPick pick = { .owner = view->window, .quick = dialog };
  pick_preview (NULL, &palette, &pick);
  adw_alert_dialog_set_extra_child (dialog, box);
  adw_alert_dialog_add_responses (dialog, "cancel", mesh_tr ("Cancel"), "ok", mesh_tr ("OK"), NULL);
  adw_alert_dialog_set_default_response (dialog, "ok");
  adw_alert_dialog_set_close_response (dialog, "cancel");
  adw_alert_dialog_set_response_appearance (dialog, "ok", ADW_RESPONSE_SUGGESTED);
  adw_alert_dialog_choose (dialog, GTK_WIDGET (view->window), NULL, quick_answered, g_object_ref (view->window));
}

static void
save_theme (ThemeEditor *view, const gchar *id, const gchar *name, const gchar *copy_from)
{
  g_autoptr (MeshThemeData) theme = mesh_theme_data_copy (current_theme (view));
  g_free (theme->name);
  theme->name = g_strdup (name);
  GdkRGBA colors[MESH_THEME_COLOR_COUNT];
  mesh_theme_effective_colors (theme, colors);
  memcpy (theme->colors, colors, sizeof colors);
  theme->set_colors = (1u << MESH_THEME_COLOR_COUNT) - 1;
  g_autoptr (GError) error = NULL;
  if (!mesh_theme_write (view->folder, id, theme, copy_from, &error))
    {
      mesh_custom_message_box_show (GTK_WIDGET (view->window), mesh_tr_context ("ThemeEditorDialog|", "Theme not saved"), error->message);
      return;
    }
  view->saved = g_strdup (id);
  gtk_window_close (view->window);
}

static void
save_clicked (GtkButton *button, ThemeEditor *view)
{
  (void) button;
  save_theme (view, view->id, current_theme (view)->name, NULL);
}

static void
save_as_answered (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (GtkWindow) window = data;
  ThemeEditor *view = editor_for (window);
  AdwAlertDialog *dialog = ADW_ALERT_DIALOG (source);
  const gchar *response = adw_alert_dialog_choose_finish (dialog, result);
  GtkEditable *entry = g_object_get_data (source, "mesh-theme-save-name");
  g_autofree gchar *name = g_strstrip (g_strdup (gtk_editable_get_text (entry)));
  if (g_strcmp0 (response, "ok") == 0 && *name)
    {
      g_autofree gchar *id = mesh_theme_free_id (view->folder, name, (const gchar *const *) view->reserved);
      save_theme (view, id, name, view->copy_from);
    }
}

static void
save_as (GtkButton *button, ThemeEditor *view)
{
  (void) button;
  AdwAlertDialog *dialog = ADW_ALERT_DIALOG (adw_alert_dialog_new (mesh_tr_context ("ThemeEditorDialog|", "Save as"), mesh_tr_context ("ThemeEditorDialog|", "Name of the new theme:")));
  GtkWidget *entry = gtk_entry_new ();
  const gchar *name = current_theme (view)->name;
  const gchar *original = change_at (view, 0)->theme->name;
  g_autofree gchar *copy = !*name || g_strcmp0 (name, original) == 0 ? mesh_tr_format ("ThemeEditorDialog|", "%1 (copy)", (const gchar *[]){ original, NULL }) : NULL;
  gtk_editable_set_text (GTK_EDITABLE (entry), copy ? copy : name);
  gtk_entry_set_activates_default (GTK_ENTRY (entry), TRUE);
  gtk_accessible_update_property (GTK_ACCESSIBLE (entry), GTK_ACCESSIBLE_PROPERTY_LABEL, mesh_tr_context ("ThemeEditorDialog|", "Name of the new theme:"), -1);
  adw_alert_dialog_set_extra_child (dialog, entry);
  g_object_set_data (G_OBJECT (dialog), "mesh-theme-save-name", entry);
  adw_alert_dialog_add_responses (dialog, "cancel", mesh_tr ("Cancel"), "ok", mesh_tr ("OK"), NULL);
  adw_alert_dialog_set_default_response (dialog, "ok");
  adw_alert_dialog_set_close_response (dialog, "cancel");
  adw_alert_dialog_set_response_appearance (dialog, "ok", ADW_RESPONSE_SUGGESTED);
  adw_alert_dialog_choose (dialog, GTK_WIDGET (view->window), NULL, save_as_answered, g_object_ref (view->window));
}

static void
open_folder (GtkButton *button, ThemeEditor *view)
{
  (void) button;
  g_autofree gchar *path = g_build_filename (view->folder, view->id, NULL);
  mesh_desktop_open_directory (path, NULL);
}

static void
discard_answered (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (GtkWindow) window = data;
  ThemeEditor *view = editor_for (window);
  view->discard_pending = FALSE;
  if (g_strcmp0 (adw_alert_dialog_choose_finish (ADW_ALERT_DIALOG (source), result), "discard") == 0)
    {
      view->position = 0;
      gtk_window_close (window);
    }
}

static gboolean
close_requested (GtkWindow *window, ThemeEditor *view)
{
  if (!view->position || view->saved)
    return FALSE;
  if (view->discard_pending)
    return TRUE;
  view->discard_pending = TRUE;
  AdwAlertDialog *dialog = ADW_ALERT_DIALOG (adw_alert_dialog_new (mesh_tr_context ("ThemeEditorDialog|", "Discard changes?"),
                                                                   mesh_tr_context ("ThemeEditorDialog|", "The theme has changes that aren't saved. Discard them?")));
  adw_alert_dialog_add_responses (dialog, "cancel", mesh_tr ("Cancel"), "discard", mesh_tr ("Discard"), NULL);
  adw_alert_dialog_set_response_appearance (dialog, "discard", ADW_RESPONSE_DESTRUCTIVE);
  adw_alert_dialog_set_close_response (dialog, "cancel");
  adw_alert_dialog_set_default_response (dialog, "cancel");
  adw_alert_dialog_choose (dialog, GTK_WIDGET (window), NULL, discard_answered, g_object_ref (window));
  return TRUE;
}

static GtkWidget *
new_button (GtkBox *box, const gchar *label, const gchar *tooltip, GCallback callback, gpointer data)
{
  GtkWidget *button = gtk_button_new_with_label (mesh_tr_context ("ThemeEditorDialog|", label));
  if (tooltip)
    gtk_widget_set_tooltip_text (button, mesh_tr_context ("ThemeEditorDialog|", tooltip));
  if (callback)
    g_signal_connect (button, "clicked", callback, data);
  gtk_box_append (box, button);
  return button;
}

static void
add_history_buttons (GtkBox *box, ThemeEditor *view, gboolean undo)
{
  GtkBox *pair = GTK_BOX (gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 0));
  gtk_widget_add_css_class (GTK_WIDGET (pair), "linked");
  const gchar *name = undo ? mesh_tr_context_noop ("ThemeEditorDialog|", "Undo") :
    mesh_tr_context_noop ("ThemeEditorDialog|", "Redo");
  GtkWidget *button = new_button (pair, name, NULL, G_CALLBACK (history_clicked), view);
  GtkMenuButton *menu = GTK_MENU_BUTTON (gtk_menu_button_new ());
  gtk_menu_button_set_icon_name (menu, "pan-down-symbolic");
  gtk_widget_set_tooltip_text (GTK_WIDGET (menu), mesh_tr_context ("ThemeEditorDialog|", name));
  gtk_box_append (pair, GTK_WIDGET (menu));
  gtk_box_append (box, GTK_WIDGET (pair));
  if (undo)
    {
      view->undo = button;
      view->undo_menu = menu;
    }
  else
    {
      view->redo = button;
      view->redo_menu = menu;
    }
}

static GtkGrid *
make_color_tab (GtkStack *stack, const gchar *id, const gchar *title, GtkWidget *preview, ThemeEditor *view)
{
  GtkWidget *tab = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 18);
  GtkWidget *left = gtk_box_new (GTK_ORIENTATION_VERTICAL, 6);
  gtk_box_append (GTK_BOX (tab), left);
  if (g_str_equal (id, "widgets"))
    new_button (GTK_BOX (left), mesh_tr_context_noop ("ThemeEditorDialog|", "Quick setup..."), mesh_tr_context_noop ("ThemeEditorDialog|", "Set every color from a background, a text and an accent color"),
                G_CALLBACK (quick_setup), view);
  GtkGrid *grid = GTK_GRID (gtk_grid_new ());
  gtk_grid_set_column_spacing (grid, 6);
  gtk_grid_set_row_spacing (grid, 6);
  gtk_box_append (GTK_BOX (left), GTK_WIDGET (grid));
  gtk_widget_set_hexpand (preview, TRUE);
  gtk_widget_set_vexpand (preview, TRUE);
  gtk_box_append (GTK_BOX (tab), preview);

  GtkWidget *scrolled = gtk_scrolled_window_new ();
  gtk_scrolled_window_set_policy (GTK_SCROLLED_WINDOW (scrolled), GTK_POLICY_AUTOMATIC, GTK_POLICY_AUTOMATIC);
  gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (scrolled), tab);
  gtk_stack_add_titled (stack, scrolled, id, mesh_tr_context ("ThemeEditorDialog|", title));
  return grid;
}

GtkWindow *
mesh_theme_editor_dialog_new (GtkWindow *parent, const gchar *folder, const gchar *id, const gchar *copy_from, const MeshThemeData *initial, const gchar *const *reserved, const gchar *font, gint font_size)
{
  g_return_val_if_fail (initial != NULL, NULL);
  GtkWindow *window = GTK_WINDOW (adw_window_new ());
  gtk_window_set_title (window, (id && *id ? mesh_tr_context ("ThemeEditorDialog|", "Edit theme") : mesh_tr_context ("ThemeEditorDialog|", "Edit theme (built in)")));
  gtk_window_set_default_size (window, 860, 650);
  gtk_window_set_transient_for (window, parent);
  gtk_window_set_modal (window, TRUE);
  gtk_window_set_destroy_with_parent (window, TRUE);
  ThemeEditor *view = g_new0 (ThemeEditor, 1);
  view->window = window;
  view->folder = g_strdup (folder);
  view->id = g_strdup (id);
  view->copy_from = g_strdup (copy_from);
  view->reserved = g_strdupv ((gchar **) reserved);
  view->font = g_strdup (font);
  view->font_size = font_size;
  view->history = g_ptr_array_new_with_free_func (free_change);
  ThemeChange *start = g_new0 (ThemeChange, 1);
  start->theme = mesh_theme_data_copy (initial);
  g_ptr_array_add (view->history, start);
  g_object_set_data_full (G_OBJECT (window), "mesh-theme-editor", view, free_editor);
  g_signal_connect (window, "close-request", G_CALLBACK (close_requested), view);

  GtkWidget *toolbar = adw_toolbar_view_new ();
  adw_toolbar_view_add_top_bar (ADW_TOOLBAR_VIEW (toolbar), adw_header_bar_new ());
  GtkWidget *body = gtk_box_new (GTK_ORIENTATION_VERTICAL, 12);
  gtk_widget_set_margin_top (body, 12);
  gtk_widget_set_margin_bottom (body, 12);
  gtk_widget_set_margin_start (body, 12);
  gtk_widget_set_margin_end (body, 12);
  adw_toolbar_view_set_content (ADW_TOOLBAR_VIEW (toolbar), body);
  adw_window_set_content (ADW_WINDOW (window), toolbar);

  GtkBox *name_row = GTK_BOX (gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 6));
  GtkWidget *label = gtk_label_new (mesh_tr_context ("ThemeEditorDialog|", "Name"));
  GtkWidget *name = gtk_entry_new ();
  gtk_accessible_update_relation (GTK_ACCESSIBLE (name), GTK_ACCESSIBLE_RELATION_LABELLED_BY, label, NULL, -1);
  gtk_editable_set_enable_undo (GTK_EDITABLE (name), FALSE);
  gtk_widget_set_hexpand (name, TRUE);
  gtk_box_append (name_row, label);
  gtk_box_append (name_row, name);
  gtk_box_append (GTK_BOX (body), GTK_WIDGET (name_row));
  view->name = GTK_EDITABLE (name);
  g_signal_connect (name, "changed", G_CALLBACK (name_changed), view);

  GtkStack *stack = GTK_STACK (gtk_stack_new ());
  GtkWidget *switcher = gtk_stack_switcher_new ();
  gtk_stack_switcher_set_stack (GTK_STACK_SWITCHER (switcher), stack);
  gtk_widget_set_halign (switcher, GTK_ALIGN_CENTER);
  gtk_widget_set_vexpand (GTK_WIDGET (stack), TRUE);
  gtk_box_append (GTK_BOX (body), switcher);
  gtk_box_append (GTK_BOX (body), GTK_WIDGET (stack));

  view->sample = mesh_theme_sample_widget_new ();
  view->console = mesh_console_preview_new ();
  view->console_css = gtk_css_provider_new ();
  mesh_log_view_add_provider (view->console, GTK_STYLE_PROVIDER (view->console_css));
  GtkGrid *widgets = make_color_tab (stack, "widgets", mesh_tr_context_noop ("ThemeEditorDialog|", "Widgets"), view->sample, view);
  GtkGrid *console = make_color_tab (stack, "console", mesh_tr_context_noop ("ThemeEditorDialog|", "Console"), view->console, view);
  for (guint i = 0; i < G_N_ELEMENTS (view->roles); ++i)
    {
      ColorPick pick = { .owner = window, .index = i };
      view->roles[i] = add_color (widgets, i, role_labels[i], &pick);
    }
  for (guint i = 0; i < G_N_ELEMENTS (view->logs); ++i)
    {
      ColorPick pick = { .owner = window, .index = i, .log = TRUE };
      GtkWidget *edit = add_color (console, i, log_labels[i], &pick);
      gtk_entry_set_placeholder_text (mesh_color_edit_entry (edit), mesh_tr_context ("ThemeEditorDialog|", "Default"));
      view->logs[i] = edit;
      view->resets[i] = gtk_button_new_with_label (mesh_tr_context ("ThemeEditorDialog|", "Reset"));
      gtk_widget_set_tooltip_text (view->resets[i], mesh_tr_context ("ThemeEditorDialog|", "Use the console's own color"));
      gtk_grid_attach (console, view->resets[i], 2, i, 1, 1);
      g_signal_connect (view->resets[i], "clicked", G_CALLBACK (reset_log),
                        g_object_get_data (G_OBJECT (edit), "mesh-theme-color"));
    }

  GtkBox *buttons = GTK_BOX (gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 6));
  if (id && *id)
    new_button (buttons, mesh_tr_context_noop ("ThemeEditorDialog|", "Open folder"), mesh_tr_context_noop ("ThemeEditorDialog|", "Open the theme's folder, to edit its stylesheet and images"), G_CALLBACK (open_folder), view);
  GtkWidget *spacer = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 0);
  gtk_widget_set_hexpand (spacer, TRUE);
  gtk_box_append (buttons, spacer);
  add_history_buttons (buttons, view, TRUE);
  add_history_buttons (buttons, view, FALSE);
  view->save = new_button (buttons, mesh_tr_context_noop ("ThemeEditorDialog|", "Save"), id && *id ? NULL : "Built-in themes can't be changed: Save as... makes one of your own.",
                           G_CALLBACK (save_clicked), view);
  gtk_widget_add_css_class (view->save, "suggested-action");
  new_button (buttons, mesh_tr_context_noop ("ThemeEditorDialog|", "Save as..."), mesh_tr_context_noop ("ThemeEditorDialog|", "Save as a new theme of your own"), G_CALLBACK (save_as), view);
  GtkWidget *close = new_button (buttons, mesh_tr_context_noop ("ThemeEditorDialog|", "Close"), NULL, NULL, NULL);
  g_signal_connect_swapped (close, "clicked", G_CALLBACK (gtk_window_close), window);
  gtk_box_append (GTK_BOX (body), GTK_WIDGET (buttons));
  g_autoptr (GSimpleActionGroup) actions = g_simple_action_group_new ();
  view->history_action = g_simple_action_new ("history", G_VARIANT_TYPE_UINT32);
  g_signal_connect (view->history_action, "activate", G_CALLBACK (history_selected), view);
  g_action_map_add_action (G_ACTION_MAP (actions), G_ACTION (view->history_action));
  gtk_widget_insert_action_group (GTK_WIDGET (window), "theme-editor", G_ACTION_GROUP (actions));
  GtkEventController *keys = gtk_event_controller_key_new ();
  gtk_event_controller_set_propagation_phase (keys, GTK_PHASE_CAPTURE);
  g_signal_connect (keys, "key-pressed", G_CALLBACK (history_key), view);
  gtk_widget_add_controller (GTK_WIDGET (window), keys);
  update_controls (view);
  return window;
}

const gchar *
mesh_theme_editor_dialog_saved_id (GtkWindow *window)
{
  return editor_for (window)->saved;
}
