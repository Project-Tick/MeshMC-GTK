#include "mesh-widgets.h"

typedef struct
{
  GtkWidget *rows;
  GtkCheckButton *accent[3];
  GtkDrawingArea *swatches[3];
  GdkRGBA colors[3];
  gboolean available[3];
  MeshThemeAccentSource source;
  gboolean updating;
  MeshThemeChoiceChanged changed;
  MeshThemeCustomAccentRequested custom;
  MeshThemeRowMenu menu;
  gpointer data;
} ThemeSelection;

static ThemeSelection *
theme_selection (GtkWidget *widget)
{
  return g_object_get_data (G_OBJECT (widget), "mesh-theme-selection");
}

static void
draw_color (GtkDrawingArea *area, cairo_t *cr, gint width, gint height, gpointer data)
{
  (void) area;
  const GdkRGBA *color = data;
  cairo_rectangle (cr, 1, 1, width - 2, height - 2);
  gdk_cairo_set_source_rgba (cr, color);
  cairo_fill_preserve (cr);
  cairo_set_source_rgba (cr, color->red * 0.67, color->green * 0.67, color->blue * 0.67, color->alpha);
  cairo_stroke (cr);
}

static void
emit_choice (GtkWidget *widget)
{
  ThemeSelection *selection = theme_selection (widget);
  if (selection->changed)
    selection->changed (widget, mesh_theme_rows_selected (selection->rows), selection->source,
                        &selection->colors[MESH_THEME_ACCENT_CUSTOM], selection->data);
}

static void
theme_changed (GtkWidget *rows, const gchar *id, gpointer data)
{
  (void) rows;
  (void) id;
  emit_choice (GTK_WIDGET (data));
}

static void
theme_menu (GtkWidget *rows, const gchar *id, GtkWidget *anchor, const GdkRectangle *point, gpointer data)
{
  (void) rows;
  GtkWidget *widget = data;
  ThemeSelection *selection = theme_selection (widget);
  if (selection->menu)
    selection->menu (widget, id, anchor, point, selection->data);
}

static void
accent_toggled (GtkCheckButton *button, GtkWidget *widget)
{
  ThemeSelection *selection = theme_selection (widget);
  if (selection->updating || !gtk_check_button_get_active (button))
    return;
  MeshThemeAccentSource source = GPOINTER_TO_UINT (g_object_get_data (G_OBJECT (button), "mesh-accent-source"));
  if (selection->source != source)
    {
      selection->source = source;
      emit_choice (widget);
    }
}

static void
pick_custom (GtkButton *button, GtkWidget *widget)
{
  (void) button;
  ThemeSelection *selection = theme_selection (widget);
  if (selection->custom)
    selection->custom (widget, &selection->colors[MESH_THEME_ACCENT_CUSTOM],
                       selection->available[MESH_THEME_ACCENT_SYSTEM] ? &selection->colors[MESH_THEME_ACCENT_SYSTEM] : NULL,
                       selection->data);
}

GtkWidget *
mesh_theme_selection_widget_new (void)
{
  GtkWidget *widget = gtk_box_new (GTK_ORIENTATION_VERTICAL, 12);
  ThemeSelection *selection = g_new0 (ThemeSelection, 1);
  GtkWidget *options = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 6);
  GtkWidget *accent_label = gtk_label_new (mesh_tr_context ("ThemeSelectionWidget|", "Accent color:"));
  gtk_box_append (GTK_BOX (options), accent_label);
  const gchar *const names[] = { "Theme's own", "System", "Custom..." };
  for (guint i = 0; i < G_N_ELEMENTS (names); ++i)
    {
      GtkWidget *option = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 4);
      selection->swatches[i] = GTK_DRAWING_AREA (gtk_drawing_area_new ());
      gtk_drawing_area_set_content_width (selection->swatches[i], 24);
      gtk_drawing_area_set_content_height (selection->swatches[i], 24);
      gtk_drawing_area_set_draw_func (selection->swatches[i], draw_color, &selection->colors[i], NULL);
      gtk_box_append (GTK_BOX (option), GTK_WIDGET (selection->swatches[i]));
      const gchar *name = mesh_tr_context ("ThemeSelectionWidget|", names[i]);
      if (i == MESH_THEME_ACCENT_CUSTOM)
        {
          GtkWidget *button = gtk_button_new_with_label (name);
          gtk_widget_set_tooltip_text (button, mesh_tr_context ("ThemeSelectionWidget|", "Choose a color of your own"));
          g_signal_connect_object (button, "clicked", G_CALLBACK (pick_custom), widget, 0);
          gtk_box_append (GTK_BOX (option), button);

          /* The indicator is grouped with the others. Its button opens
           * the picker even when Custom is already the current choice. */
          selection->accent[i] = GTK_CHECK_BUTTON (gtk_check_button_new ());
          gtk_widget_set_can_target (GTK_WIDGET (selection->accent[i]), FALSE);
          gtk_widget_set_focusable (GTK_WIDGET (selection->accent[i]), FALSE);
        }
      else
        selection->accent[i] = GTK_CHECK_BUTTON (gtk_check_button_new_with_label (name));
      if (i > 0)
        gtk_check_button_set_group (selection->accent[i], selection->accent[0]);
      gtk_box_prepend (GTK_BOX (option), GTK_WIDGET (selection->accent[i]));
      g_object_set_data (G_OBJECT (selection->accent[i]), "mesh-accent-source", GUINT_TO_POINTER (i));
      g_signal_connect_object (selection->accent[i], "toggled", G_CALLBACK (accent_toggled), widget, 0);
      gtk_box_append (GTK_BOX (options), option);
    }
  gtk_box_append (GTK_BOX (widget), options);
  selection->rows = mesh_theme_rows_new ();
  mesh_theme_rows_set_callbacks (selection->rows, theme_changed, theme_menu, widget);
  gtk_box_append (GTK_BOX (widget), selection->rows);
  g_object_set_data_full (G_OBJECT (widget), "mesh-theme-selection", selection, g_free);
  gtk_check_button_set_active (selection->accent[0], TRUE);
  return widget;
}

void
mesh_theme_selection_widget_set_entries (GtkWidget *widget, const MeshThemeRowSpec *entries, gsize length)
{
  mesh_theme_rows_set_entries (theme_selection (widget)->rows, entries, length);
}

void
mesh_theme_selection_widget_set_choice (GtkWidget *widget, const gchar *id, MeshThemeAccentSource source, const GdkRGBA *theme, const GdkRGBA *system, const GdkRGBA *custom)
{
  g_return_if_fail ((guint) source < 3);
  ThemeSelection *selection = theme_selection (widget);
  const GdkRGBA *const colors[] = { theme, system, custom };
  selection->updating = TRUE;
  selection->source = source;
  mesh_theme_rows_set_selected (selection->rows, id);
  for (guint i = 0; i < G_N_ELEMENTS (colors); ++i)
    {
      selection->available[i] = colors[i] != NULL;
      selection->colors[i] = colors[i] ? *colors[i] : (GdkRGBA){ 0, 0, 0, 0 };
      gtk_widget_queue_draw (GTK_WIDGET (selection->swatches[i]));
    }
  gtk_widget_set_sensitive (GTK_WIDGET (selection->accent[MESH_THEME_ACCENT_SYSTEM]), system != NULL);
  gtk_check_button_set_active (selection->accent[source], TRUE);
  selection->updating = FALSE;
}

void
mesh_theme_selection_widget_commit_custom (GtkWidget *widget, const GdkRGBA *color)
{
  ThemeSelection *selection = theme_selection (widget);
  mesh_theme_selection_widget_set_choice (widget, mesh_theme_rows_selected (selection->rows), MESH_THEME_ACCENT_CUSTOM,
                                          selection->available[0] ? &selection->colors[0] : NULL,
                                          selection->available[1] ? &selection->colors[1] : NULL, color);
  emit_choice (widget);
}

void
mesh_theme_selection_widget_set_callbacks (GtkWidget *widget, MeshThemeChoiceChanged changed, MeshThemeCustomAccentRequested custom, MeshThemeRowMenu menu, gpointer data)
{
  ThemeSelection *selection = theme_selection (widget);
  selection->changed = changed;
  selection->custom = custom;
  selection->menu = menu;
  selection->data = data;
}
