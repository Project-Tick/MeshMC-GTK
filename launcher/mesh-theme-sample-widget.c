#include "mesh-widgets.h"

typedef struct
{
  GtkCssProvider *provider;
  GdkDisplay *display;
  gchar *css_class;
} ThemeSample;

static gint sample_serial;

static void
theme_sample_free (gpointer data)
{
  ThemeSample *sample = data;
  if (sample->display)
    gtk_style_context_remove_provider_for_display (sample->display, GTK_STYLE_PROVIDER (sample->provider));
  g_clear_object (&sample->display);
  g_object_unref (sample->provider);
  g_free (sample->css_class);
  g_free (sample);
}

static void
palette_css (GString *css, const gchar *scope, const gchar *selector, const gchar *property, MeshColor color)
{
  GdkRGBA rgba = { color.red, color.green, color.blue, color.alpha };
  g_autofree gchar *value = gdk_rgba_to_string (&rgba);
  g_string_append_printf (css, ".%s%s { %s: %s; }\n", scope, selector, property, value);
}

void
mesh_theme_sample_widget_set_palette (GtkWidget *widget, const MeshThemePreviewPalette *palette, const MeshColor *tooltip_background, const MeshColor *tooltip_text)
{
  ThemeSample *sample = g_object_get_data (G_OBJECT (widget), "mesh-theme-sample");
  g_autoptr (GString) css = g_string_new (NULL);
  const gchar *scope = sample->css_class;
  if (palette)
    {
      palette_css (css, scope, "", "background-color", palette->window);
      palette_css (css, scope, "", "color", palette->window_text);
      palette_css (css, scope, " list", "background-color", palette->base);
      palette_css (css, scope, " list", "color", palette->text);
      palette_css (css, scope, " list row:selected", "background-color", palette->highlight);
      palette_css (css, scope, " list row:selected", "color", palette->highlighted_text);
      palette_css (css, scope, " entry", "background-color", palette->base);
      palette_css (css, scope, " entry", "color", palette->text);
      palette_css (css, scope, " entry selection", "background-color", palette->highlight);
      palette_css (css, scope, " entry selection", "color", palette->highlighted_text);
      palette_css (css, scope, " button", "background-color", palette->button);
      palette_css (css, scope, " button", "color", palette->button_text);
      palette_css (css, scope, " button.suggested-action", "background-color", palette->highlight);
      palette_css (css, scope, " button.suggested-action", "color", palette->highlighted_text);
      palette_css (css, scope, " progress", "background-color", palette->highlight);
      palette_css (css, scope, " .sample-link", "color", palette->link);
      palette_css (css, scope, " .sample-tooltip", "background-color", tooltip_background ? *tooltip_background : palette->base);
      palette_css (css, scope, " .sample-tooltip", "color", tooltip_text ? *tooltip_text : palette->text);
    }
  gtk_css_provider_load_from_string (sample->provider, css->str);
}

static void
add_field (GtkGrid *fields, gint row, const gchar *text, GtkWidget *field)
{
  GtkWidget *label = gtk_label_new (text);
  gtk_label_set_xalign (GTK_LABEL (label), 0.0f);
  gtk_widget_set_hexpand (field, TRUE);
  gtk_accessible_update_relation (GTK_ACCESSIBLE (field), GTK_ACCESSIBLE_RELATION_LABELLED_BY, label, NULL, -1);
  gtk_grid_attach (fields, label, 0, row, 1, 1);
  gtk_grid_attach (fields, field, 1, row, 1, 1);
}

GtkWidget *
mesh_theme_sample_widget_new (void)
{
  GtkWidget *widget = gtk_box_new (GTK_ORIENTATION_VERTICAL, 8);
  ThemeSample *sample = g_new0 (ThemeSample, 1);
  sample->provider = gtk_css_provider_new ();
  sample->display = g_object_ref (gtk_widget_get_display (widget));
  sample->css_class = g_strdup_printf ("mesh-theme-sample-%d", g_atomic_int_add (&sample_serial, 1));
  gtk_widget_add_css_class (widget, sample->css_class);
  gtk_style_context_add_provider_for_display (sample->display, GTK_STYLE_PROVIDER (sample->provider), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION + 1);
  g_object_set_data_full (G_OBJECT (widget), "mesh-theme-sample", sample, theme_sample_free);

  GtkWidget *tabs = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 0);
  gtk_widget_add_css_class (tabs, "linked");
  GtkWidget *instances = gtk_toggle_button_new_with_label (mesh_tr_context ("ThemeSampleWidget|", "Instances"));
  GtkWidget *settings = gtk_toggle_button_new_with_label (mesh_tr_context ("ThemeSampleWidget|", "Settings"));
  gtk_toggle_button_set_group (GTK_TOGGLE_BUTTON (settings), GTK_TOGGLE_BUTTON (instances));
  gtk_toggle_button_set_active (GTK_TOGGLE_BUTTON (instances), TRUE);
  gtk_box_append (GTK_BOX (tabs), instances);
  gtk_box_append (GTK_BOX (tabs), settings);
  gtk_widget_set_halign (tabs, GTK_ALIGN_START);
  gtk_box_append (GTK_BOX (widget), tabs);

  GtkWidget *list = gtk_list_box_new ();
  gtk_widget_add_css_class (list, "boxed-list");
  const gchar *worlds[] = { mesh_tr_context_noop ("ThemeSampleWidget|", "Survival world"), mesh_tr_context_noop ("ThemeSampleWidget|", "Modded adventure"), mesh_tr_context_noop ("ThemeSampleWidget|", "Creative builds"), mesh_tr_context_noop ("ThemeSampleWidget|", "Snapshot testing") };
  for (guint i = 0; i < G_N_ELEMENTS (worlds); ++i)
    {
      GtkWidget *label = gtk_label_new (mesh_tr_context ("ThemeSampleWidget|", worlds[i]));
      gtk_label_set_xalign (GTK_LABEL (label), 0.0f);
      gtk_widget_set_margin_start (label, 8);
      gtk_list_box_append (GTK_LIST_BOX (list), label);
    }
  gtk_list_box_select_row (GTK_LIST_BOX (list), gtk_list_box_get_row_at_index (GTK_LIST_BOX (list), 1));
  gtk_box_append (GTK_BOX (widget), list);

  GtkWidget *fields = gtk_grid_new ();
  gtk_grid_set_column_spacing (GTK_GRID (fields), 12);
  gtk_grid_set_row_spacing (GTK_GRID (fields), 6);
  GtkWidget *name = gtk_entry_new ();
  gtk_editable_set_text (GTK_EDITABLE (name), mesh_tr_context ("ThemeSampleWidget|", "Modded adventure"));
  gtk_editable_select_region (GTK_EDITABLE (name), 0, 6);
  add_field (GTK_GRID (fields), 0, mesh_tr_context ("ThemeSampleWidget|", "Name:"), name);
  const gchar *const versions[] = { "1.21.4", "1.20.1", "1.12.2", NULL };
  add_field (GTK_GRID (fields), 1, mesh_tr_context ("ThemeSampleWidget|", "Version:"), gtk_drop_down_new_from_strings (versions));
  GtkWidget *memory = gtk_spin_button_new_with_range (512, 65536, 128);
  gtk_spin_button_set_value (GTK_SPIN_BUTTON (memory), 4096);
  GtkWidget *memory_row = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 6);
  gtk_box_append (GTK_BOX (memory_row), memory);
  gtk_box_append (GTK_BOX (memory_row), gtk_label_new ("MiB"));
  add_field (GTK_GRID (fields), 2, mesh_tr_context ("ThemeSampleWidget|", "Memory:"), memory_row);
  gtk_box_append (GTK_BOX (widget), fields);

  GtkWidget *boxes = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 12);
  GtkWidget *check = gtk_check_button_new_with_label (mesh_tr_context ("ThemeSampleWidget|", "Check box"));
  gtk_check_button_set_active (GTK_CHECK_BUTTON (check), TRUE);
  gtk_box_append (GTK_BOX (boxes), check);
  g_autoptr (GtkWidget) group = g_object_ref_sink (gtk_check_button_new ());
  GtkWidget *radio = gtk_check_button_new_with_label (mesh_tr_context ("ThemeSampleWidget|", "Radio button"));
  gtk_check_button_set_group (GTK_CHECK_BUTTON (radio), GTK_CHECK_BUTTON (group));
  gtk_check_button_set_active (GTK_CHECK_BUTTON (radio), TRUE);
  gtk_box_append (GTK_BOX (boxes), radio);
  gtk_widget_set_sensitive (radio, TRUE);
  gtk_box_append (GTK_BOX (widget), boxes);
  g_object_set_data_full (G_OBJECT (widget), "mesh-sample-radio-group", g_steal_pointer (&group), g_object_unref);

  GtkWidget *progress = gtk_progress_bar_new ();
  gtk_progress_bar_set_fraction (GTK_PROGRESS_BAR (progress), 0.6);
  gtk_progress_bar_set_show_text (GTK_PROGRESS_BAR (progress), TRUE);
  gtk_box_append (GTK_BOX (widget), progress);

  GtkWidget *links = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 8);
  GtkWidget *link = gtk_label_new (mesh_tr_context ("ThemeSampleWidget|", "A link"));
  g_autoptr (PangoAttrList) attrs = pango_attr_list_new ();
  pango_attr_list_insert (attrs, pango_attr_underline_new (PANGO_UNDERLINE_SINGLE));
  gtk_label_set_attributes (GTK_LABEL (link), attrs);
  gtk_label_set_xalign (GTK_LABEL (link), 0.0f);
  gtk_widget_set_hexpand (link, TRUE);
  gtk_widget_add_css_class (link, "sample-link");
  gtk_box_append (GTK_BOX (links), link);
  GtkWidget *tip = gtk_label_new (mesh_tr_context ("ThemeSampleWidget|", "A tooltip"));
  gtk_widget_add_css_class (tip, "sample-tooltip");
  gtk_box_append (GTK_BOX (links), tip);
  gtk_box_append (GTK_BOX (widget), links);

  GtkWidget *buttons = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 6);
  GtkWidget *launch = gtk_button_new_with_label (mesh_tr_context ("ThemeSampleWidget|", "Launch"));
  gtk_widget_add_css_class (launch, "suggested-action");
  gtk_box_append (GTK_BOX (buttons), launch);
  gtk_box_append (GTK_BOX (buttons), gtk_button_new_with_label (mesh_tr_context ("ThemeSampleWidget|", "Edit")));
  GtkWidget *disabled = gtk_button_new_with_label (mesh_tr_context ("ThemeSampleWidget|", "Disabled"));
  gtk_widget_set_sensitive (disabled, FALSE);
  gtk_box_append (GTK_BOX (buttons), disabled);
  gtk_box_append (GTK_BOX (widget), buttons);

  GtkWidget *off = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 6);
  GtkWidget *off_entry = gtk_entry_new ();
  gtk_editable_set_text (GTK_EDITABLE (off_entry), mesh_tr_context ("ThemeSampleWidget|", "Some text"));
  gtk_box_append (GTK_BOX (off), off_entry);
  GtkWidget *off_check = gtk_check_button_new_with_label (mesh_tr_context ("ThemeSampleWidget|", "Check box"));
  gtk_check_button_set_active (GTK_CHECK_BUTTON (off_check), TRUE);
  gtk_box_append (GTK_BOX (off), off_check);
  GtkWidget *frame = gtk_frame_new (mesh_tr_context ("ThemeSampleWidget|", "Disabled"));
  gtk_frame_set_child (GTK_FRAME (frame), off);
  gtk_widget_set_sensitive (frame, FALSE);
  gtk_box_append (GTK_BOX (widget), frame);

  return widget;
}
