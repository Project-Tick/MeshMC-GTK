#include <math.h>

#include "mesh-dialogs.h"

typedef struct
{
  GtkWidget *preview;
  GtkWidget *field;
  GtkWidget *hue_strip;
  GtkEntry *hex;
  GdkRGBA color;
  float hue;
  float saturation;
  float brightness;
  gboolean updating;
  MeshAccentPreview preview_palette;
  gpointer data;
  GDestroyNotify destroy;
} AccentDialog;

static const gchar *const suggestions[] = {
  "#0078d4", "#8764b8", "#e3008c", "#d13438", "#f7630c", "#ffb900", "#10893e", "#00b7c3", "#69797e"
};

static AccentDialog *
accent_dialog (AdwAlertDialog *dialog)
{
  return g_object_get_data (G_OBJECT (dialog), "mesh-accent-dialog");
}

static void
free_dialog (gpointer data)
{
  AccentDialog *view = data;
  if (view->destroy)
    view->destroy (view->data);
  g_free (view);
}

static gchar *
hex_for (const GdkRGBA *color)
{
  return g_strdup_printf ("#%02x%02x%02x", (guint) roundf (color->red * 255), (guint) roundf (color->green * 255),
                          (guint) roundf (color->blue * 255));
}

static void
refresh (AccentDialog *view, gboolean update_hex)
{
  gtk_widget_queue_draw (view->field);
  gtk_widget_queue_draw (view->hue_strip);
  if (update_hex)
    {
      g_autofree gchar *hex = hex_for (&view->color);
      view->updating = TRUE;
      gtk_editable_set_text (GTK_EDITABLE (view->hex), hex);
      view->updating = FALSE;
    }
  MeshThemePreviewPalette palette = { 0 };
  if (view->preview_palette)
    view->preview_palette (&view->color, &palette, view->data);
  mesh_theme_preview_set_palette (view->preview, &palette);
  gtk_accessible_update_property (GTK_ACCESSIBLE (view->hue_strip), GTK_ACCESSIBLE_PROPERTY_VALUE_NOW,
                                  (gdouble) view->hue * 359.0, -1);
  g_autofree gchar *reading = hex_for (&view->color);
  gtk_accessible_update_property (GTK_ACCESSIBLE (view->field), GTK_ACCESSIBLE_PROPERTY_DESCRIPTION, reading, -1);
}

static void
set_color (AccentDialog *view, const GdkRGBA *color, gboolean update_hex)
{
  float hue;
  view->color = *color;
  view->color.alpha = 1.0f;
  gtk_rgb_to_hsv (color->red, color->green, color->blue, &hue, &view->saturation, &view->brightness);
  if (!update_hex || view->saturation > 0.0f)
    view->hue = hue;
  refresh (view, update_hex);
}

static void
set_hsv (AccentDialog *view, float hue, float saturation, float brightness)
{
  view->hue = CLAMP (hue, 0.0f, 1.0f);
  view->saturation = CLAMP (saturation, 0.0f, 1.0f);
  view->brightness = CLAMP (brightness, 0.0f, 1.0f);
  gtk_hsv_to_rgb (view->hue, view->saturation, view->brightness, &view->color.red, &view->color.green, &view->color.blue);
  refresh (view, TRUE);
}

static void
marker (cairo_t *cr, double x, double y)
{
  cairo_arc (cr, x, y, 6, 0, 2 * G_PI);
  cairo_set_source_rgb (cr, 0, 0, 0);
  cairo_set_line_width (cr, 3);
  cairo_stroke_preserve (cr);
  cairo_set_source_rgb (cr, 1, 1, 1);
  cairo_set_line_width (cr, 1.5);
  cairo_stroke (cr);
}

static void
draw_field (GtkDrawingArea *area, cairo_t *cr, gint width, gint height, gpointer data)
{
  AccentDialog *view = data;
  const gboolean hue = GTK_WIDGET (area) == view->hue_strip;
  const double left = hue ? 8 : 6;
  const double top = hue ? 3 : 6;
  const double w = MAX (1.0, width - 2.0 * left), h = MAX (1.0, height - 2.0 * top);
  cairo_pattern_t *gradient = cairo_pattern_create_linear (left, 0, left + w, 0);
  if (hue)
    {
      for (guint i = 0; i <= 6; ++i)
        {
          float r, g, b;
          gtk_hsv_to_rgb ((float) i / 6.0f, 1.0f, 1.0f, &r, &g, &b);
          cairo_pattern_add_color_stop_rgb (gradient, (double) i / 6.0, r, g, b);
        }
    }
  else
    {
      float r, g, b;
      gtk_hsv_to_rgb (view->hue, 1.0f, 1.0f, &r, &g, &b);
      cairo_pattern_add_color_stop_rgb (gradient, 0, 1, 1, 1);
      cairo_pattern_add_color_stop_rgb (gradient, 1, r, g, b);
    }
  cairo_rectangle (cr, left, top, w, h);
  cairo_set_source (cr, gradient);
  cairo_fill (cr);
  cairo_pattern_destroy (gradient);
  if (!hue)
    {
      cairo_pattern_t *value = cairo_pattern_create_linear (0, top, 0, top + h);
      cairo_pattern_add_color_stop_rgba (value, 0, 0, 0, 0, 0);
      cairo_pattern_add_color_stop_rgba (value, 1, 0, 0, 0, 1);
      cairo_set_source (cr, value);
      cairo_rectangle (cr, left, top, w, h);
      cairo_fill (cr);
      cairo_pattern_destroy (value);
    }
  marker (cr, left + w * (hue ? view->hue : view->saturation), top + h * (hue ? 0.5 : 1.0 - view->brightness));
  if (gtk_widget_has_visible_focus (GTK_WIDGET (area)))
    {
      GdkRGBA fg;
      gtk_widget_get_color (GTK_WIDGET (area), &fg);
      gdk_cairo_set_source_rgba (cr, &fg);
      cairo_set_line_width (cr, 1.0);
      const gdouble dashes[] = { 2, 2 };
      cairo_set_dash (cr, dashes, G_N_ELEMENTS (dashes), 0);
      cairo_rectangle (cr, 0.5, 0.5, width - 1, height - 1);
      cairo_stroke (cr);
    }
}

static void
choose_from_point (GtkGestureDrag *drag, double x, double y, AdwAlertDialog *dialog)
{
  AccentDialog *view = accent_dialog (dialog);
  GtkWidget *area = gtk_event_controller_get_widget (GTK_EVENT_CONTROLLER (drag));
  float width = gtk_widget_get_width (area), height = gtk_widget_get_height (area);
  if (area == view->hue_strip)
    set_hsv (view, roundf (359.0f * (x - 8.0f) / MAX (1.0f, width - 16.0f)) / 359.0f, view->saturation, view->brightness);
  else
    set_hsv (view, view->hue, (x - 6.0f) / MAX (1.0f, width - 12.0f), 1.0f - (y - 6.0f) / MAX (1.0f, height - 12.0f));
}

static void
drag_begin (GtkGestureDrag *drag, double x, double y, AdwAlertDialog *dialog)
{
  gtk_widget_grab_focus (gtk_event_controller_get_widget (GTK_EVENT_CONTROLLER (drag)));
  choose_from_point (drag, x, y, dialog);
}

static void
drag_update (GtkGestureDrag *drag, double dx, double dy, AdwAlertDialog *dialog)
{
  double x, y;
  if (gtk_gesture_drag_get_start_point (drag, &x, &y))
    choose_from_point (drag, x + dx, y + dy, dialog);
}

static gboolean
key_pressed (GtkEventControllerKey *key, guint value, guint code, GdkModifierType mods, AdwAlertDialog *dialog)
{
  (void) code;
  (void) mods;
  AccentDialog *view = accent_dialog (dialog);
  if (gtk_event_controller_get_widget (GTK_EVENT_CONTROLLER (key)) == view->hue_strip)
    {
      gint step = value == GDK_KEY_Left ? -1 : value == GDK_KEY_Right   ? 1
                                           : value == GDK_KEY_Page_Down ? -10
                                           : value == GDK_KEY_Page_Up   ? 10
                                                                        : 0;
      if (!step)
        return FALSE;
      set_hsv (view, view->hue + step / 359.0f, view->saturation, view->brightness);
    }
  else
    {
      float s = view->saturation, v = view->brightness;
      switch (value)
        {
        case GDK_KEY_Left:
          s -= 0.01f;
          break;
        case GDK_KEY_Right:
          s += 0.01f;
          break;
        case GDK_KEY_Down:
          v -= 0.01f;
          break;
        case GDK_KEY_Up:
          v += 0.01f;
          break;
        default:
          return FALSE;
        }
      set_hsv (view, view->hue, s, v);
    }
  return TRUE;
}

static void
hex_changed (GtkEditable *entry, AdwAlertDialog *dialog)
{
  AccentDialog *view = accent_dialog (dialog);
  if (view->updating)
    return;
  const gchar *text = gtk_editable_get_text (entry);
  if (*text == '#')
    ++text;
  if (strlen (text) != 6 || strspn (text, "0123456789abcdefABCDEF") != 6)
    return;
  g_autofree gchar *hex = g_strconcat ("#", text, NULL);
  GdkRGBA color;
  if (gdk_rgba_parse (&color, hex))
    set_color (view, &color, FALSE);
}

static void
draw_swatch (GtkDrawingArea *area, cairo_t *cr, gint width, gint height, gpointer data)
{
  (void) area;
  const GdkRGBA *color = data;
  cairo_arc (cr, width / 2.0, height / 2.0, MIN (width, height) / 2.0 - 1, 0, 2 * G_PI);
  gdk_cairo_set_source_rgba (cr, color);
  cairo_fill_preserve (cr);
  cairo_set_source_rgba (cr, color->red * 0.67, color->green * 0.67, color->blue * 0.67, 1);
  cairo_set_line_width (cr, 1.0);
  cairo_stroke (cr);
}

static void
swatch_clicked (GtkButton *button, AdwAlertDialog *dialog)
{
  GdkRGBA *color = g_object_get_data (G_OBJECT (button), "mesh-swatch-color");
  set_color (accent_dialog (dialog), color, TRUE);
}

static void
append_swatch (GtkBox *row, const GdkRGBA *color, const gchar *label, AdwAlertDialog *dialog)
{
  GtkWidget *button = gtk_button_new ();
  GtkWidget *area = gtk_drawing_area_new ();
  gtk_widget_add_css_class (button, "flat");
  gtk_drawing_area_set_content_width (GTK_DRAWING_AREA (area), 22);
  gtk_drawing_area_set_content_height (GTK_DRAWING_AREA (area), 22);
  GdkRGBA *owned = gdk_rgba_copy (color);
  gtk_drawing_area_set_draw_func (GTK_DRAWING_AREA (area), draw_swatch, owned, NULL);
  g_object_set_data_full (G_OBJECT (button), "mesh-swatch-color", owned, (GDestroyNotify) gdk_rgba_free);
  gtk_button_set_child (GTK_BUTTON (button), area);
  gtk_widget_set_tooltip_text (button, label);
  gtk_accessible_update_property (GTK_ACCESSIBLE (button), GTK_ACCESSIBLE_PROPERTY_LABEL, label, -1);
  g_signal_connect_object (button, "clicked", G_CALLBACK (swatch_clicked), dialog, 0);
  gtk_box_append (row, button);
}

static GtkWidget *
new_area (AdwAlertDialog *dialog, AccentDialog *view, gboolean hue)
{
  GtkWidget *area = gtk_drawing_area_new ();
  gtk_drawing_area_set_content_width (GTK_DRAWING_AREA (area), 200);
  gtk_drawing_area_set_content_height (GTK_DRAWING_AREA (area), hue ? 18 : 120);
  gtk_drawing_area_set_draw_func (GTK_DRAWING_AREA (area), draw_field, view, NULL);
  gtk_widget_set_hexpand (area, TRUE);
  gtk_widget_set_focusable (area, TRUE);
  gtk_widget_set_cursor_from_name (area, hue ? "pointer" : "crosshair");
  gtk_accessible_update_property (GTK_ACCESSIBLE (area), GTK_ACCESSIBLE_PROPERTY_LABEL,
                                  hue ? mesh_tr ("Hue") : mesh_tr ("Saturation and brightness"), -1);
  GtkGesture *drag = gtk_gesture_drag_new ();
  g_signal_connect_object (drag, "drag-begin", G_CALLBACK (drag_begin), dialog, 0);
  g_signal_connect_object (drag, "drag-update", G_CALLBACK (drag_update), dialog, 0);
  gtk_widget_add_controller (area, GTK_EVENT_CONTROLLER (drag));
  GtkEventController *keys = gtk_event_controller_key_new ();
  g_signal_connect_object (keys, "key-pressed", G_CALLBACK (key_pressed), dialog, 0);
  gtk_widget_add_controller (area, keys);
  return area;
}

static void
answered (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (GTask) task = data;
  AdwAlertDialog *dialog = ADW_ALERT_DIALOG (source);
  const gchar *response = adw_alert_dialog_choose_finish (dialog, result);
  if (!g_task_return_error_if_cancelled (task))
    g_task_return_pointer (task, g_strcmp0 (response, "ok") == 0 ? gdk_rgba_copy (&accent_dialog (dialog)->color) : NULL,
                           (GDestroyNotify) gdk_rgba_free);
}

void
mesh_accent_color_dialog_choose (GtkWidget *parent, const gchar *title, const GdkRGBA *initial, const GdkRGBA *system, const GdkRGBA *extra, gsize count, MeshAccentPreview preview, gpointer preview_data, GDestroyNotify destroy, GCancellable *cancel, GAsyncReadyCallback callback, gpointer data)
{
  g_autoptr (GTask) task = g_task_new (NULL, cancel, callback, data);
  if (g_task_return_error_if_cancelled (task))
    {
      if (destroy)
        destroy (preview_data);
      return;
    }
  const gchar *context = "AccentColorDialog|";
  AdwAlertDialog *dialog = ADW_ALERT_DIALOG (adw_alert_dialog_new (title ? title : mesh_tr_context (context, "Accent color"), NULL));
  AccentDialog *view = g_new0 (AccentDialog, 1);
  view->preview_palette = preview;
  view->data = preview_data;
  view->destroy = destroy;
  g_object_set_data_full (G_OBJECT (dialog), "mesh-accent-dialog", view, free_dialog);
  GtkBox *box = GTK_BOX (gtk_box_new (GTK_ORIENTATION_VERTICAL, 8));
  const MeshThemePreviewPalette blank = { 0 };
  view->preview = mesh_theme_preview_new (&blank);
  gtk_widget_set_halign (view->preview, GTK_ALIGN_CENTER);
  gtk_box_append (box, view->preview);

  GtkBox *swatches = GTK_BOX (gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 3));
  gtk_widget_set_halign (GTK_WIDGET (swatches), GTK_ALIGN_CENTER);
  if (system)
    append_swatch (swatches, system, mesh_tr_context (context, "The system's accent color"), dialog);
  if (extra)
    for (gsize i = 0; i < count; ++i)
      {
        g_autofree gchar *label = hex_for (&extra[i]);
        append_swatch (swatches, &extra[i], label, dialog);
      }
  else
    for (guint i = 0; i < G_N_ELEMENTS (suggestions); ++i)
      {
        GdkRGBA color;
        gdk_rgba_parse (&color, suggestions[i]);
        append_swatch (swatches, &color, suggestions[i], dialog);
      }
  gtk_box_append (box, GTK_WIDGET (swatches));

  view->field = new_area (dialog, view, FALSE);
  view->hue_strip = new_area (dialog, view, TRUE);
  gtk_box_append (box, view->field);
  gtk_box_append (box, view->hue_strip);
  GtkWidget *hex_row = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 6);
  GtkWidget *label = gtk_label_new_with_mnemonic ("_Hex");
  view->hex = GTK_ENTRY (gtk_entry_new ());
  gtk_entry_set_max_length (view->hex, 7);
  gtk_entry_set_activates_default (view->hex, TRUE);
  gtk_editable_set_width_chars (GTK_EDITABLE (view->hex), 8);
  gtk_label_set_mnemonic_widget (GTK_LABEL (label), GTK_WIDGET (view->hex));
  gtk_box_append (GTK_BOX (hex_row), label);
  gtk_box_append (GTK_BOX (hex_row), GTK_WIDGET (view->hex));
  gtk_widget_set_halign (hex_row, GTK_ALIGN_CENTER);
  gtk_box_append (box, hex_row);
  g_signal_connect_object (view->hex, "changed", G_CALLBACK (hex_changed), dialog, 0);

  adw_alert_dialog_set_extra_child (dialog, GTK_WIDGET (box));
  adw_alert_dialog_add_responses (dialog, "cancel", mesh_tr ("Cancel"), "ok", mesh_tr ("OK"), NULL);
  adw_alert_dialog_set_default_response (dialog, "ok");
  adw_alert_dialog_set_close_response (dialog, "cancel");
  adw_alert_dialog_set_response_appearance (dialog, "ok", ADW_RESPONSE_SUGGESTED);
  GdkRGBA fallback;
  gdk_rgba_parse (&fallback, suggestions[0]);
  set_color (view, initial ? initial : &fallback, TRUE);
  adw_alert_dialog_choose (dialog, parent, cancel, answered, g_steal_pointer (&task));
}

GdkRGBA *
mesh_accent_color_dialog_finish (GAsyncResult *result, GError **error)
{
  return g_task_propagate_pointer (G_TASK (result), error);
}
