#include "mesh-widgets.h"

typedef struct
{
  GtkEntry *entry;
  GtkDrawingArea *swatch;
  GdkRGBA color;
  GdkRGBA shown;
  GdkRGBA tried;
  gboolean has_color;
  gboolean has_shown;
  gboolean has_tried;
  gboolean updating;
  gboolean modified;
  MeshColorEditChanged changed;
  gpointer changed_data;
} ColorEdit;

static ColorEdit *
color_edit (GtkWidget *widget)
{
  return g_object_get_data (G_OBJECT (widget), "mesh-color-edit");
}

static gboolean
parse_color (const gchar *text, GdkRGBA *color)
{
  g_autofree gchar *value = g_strstrip (g_strdup (text));
  if (!*value)
    return FALSE;
  const gchar *hex = *value == '#' ? value + 1 : value;
  gsize length = strlen (hex);
  if (strspn (hex, "0123456789abcdefABCDEF") == length)
    {
      if (length == 8)
        {
          g_autofree gchar *rgba = g_strdup_printf ("#%.6s%.2s", hex + 2, hex);
          return gdk_rgba_parse (color, rgba);
        }
      if (length == 3 || length == 6 || length == 9 || length == 12)
        {
          g_autofree gchar *code = g_strconcat ("#", hex, NULL);
          return gdk_rgba_parse (color, code);
        }
    }
  return gdk_rgba_parse (color, value);
}

static void
draw_swatch (GtkDrawingArea *area, cairo_t *cr, gint width, gint height, gpointer data)
{
  ColorEdit *edit = data;
  const GdkRGBA *color = edit->has_tried ? &edit->tried : edit->has_color ? &edit->color
                                                      : edit->has_shown   ? &edit->shown
                                                                          : NULL;
  gdouble side = MIN (width, height) - 1.0;
  if (side <= 0)
    return;
  cairo_rectangle (cr, (width - side) / 2.0, (height - side) / 2.0, side, side);
  if (color)
    {
      gdk_cairo_set_source_rgba (cr, color);
      cairo_fill_preserve (cr);
      cairo_set_source_rgba (cr, color->red * 0.67, color->green * 0.67, color->blue * 0.67, 1.0);
    }
  else
    {
      GdkRGBA edge;
      gtk_widget_get_color (GTK_WIDGET (area), &edge);
      edge.alpha *= 0.4;
      gdk_cairo_set_source_rgba (cr, &edge);
    }
  cairo_set_line_width (cr, 1.0);
  cairo_stroke (cr);
}

static void
notify_change (GtkWidget *widget, MeshColorEditEvent event, const GdkRGBA *color)
{
  ColorEdit *edit = color_edit (widget);
  if (edit->changed)
    edit->changed (widget, event, color, edit->changed_data);
}

static void
entry_changed (GtkEditable *entry, GtkWidget *widget)
{
  ColorEdit *edit = color_edit (widget);
  if (edit->updating)
    return;
  edit->modified = TRUE;
  edit->has_tried = parse_color (gtk_editable_get_text (entry), &edit->tried);
  gtk_widget_queue_draw (GTK_WIDGET (edit->swatch));
  if (edit->has_tried)
    notify_change (widget, MESH_COLOR_EDIT_PREVIEW, &edit->tried);
}

void
mesh_color_edit_set_color (GtkWidget *widget, const GdkRGBA *color, const GdkRGBA *shown)
{
  ColorEdit *edit = color_edit (widget);
  edit->has_color = color != NULL;
  if (color)
    edit->color = *color;
  edit->has_shown = shown != NULL;
  if (shown)
    edit->shown = *shown;
  edit->has_tried = FALSE;
  edit->modified = FALSE;
  edit->updating = TRUE;
  g_autofree gchar *text = color ? g_strdup_printf ("#%02x%02x%02x",
                                                    (guint) (CLAMP (color->red, 0, 1) * 255 + 0.5), (guint) (CLAMP (color->green, 0, 1) * 255 + 0.5),
                                                    (guint) (CLAMP (color->blue, 0, 1) * 255 + 0.5))
                                 : NULL;
  gtk_editable_set_text (GTK_EDITABLE (edit->entry), text ? text : "");
  edit->updating = FALSE;
  gtk_widget_queue_draw (GTK_WIDGET (edit->swatch));
}

gboolean
mesh_color_edit_abandon (GtkWidget *widget)
{
  ColorEdit *edit = color_edit (widget);
  if (!edit->modified)
    return FALSE;
  mesh_color_edit_set_color (widget, edit->has_color ? &edit->color : NULL, edit->has_shown ? &edit->shown : NULL);
  notify_change (widget, MESH_COLOR_EDIT_ABANDONED, NULL);
  return TRUE;
}

static void
finish_editing (GtkWidget *widget)
{
  ColorEdit *edit = color_edit (widget);
  if (!edit->modified)
    return;
  if (!edit->has_tried || (edit->has_color && gdk_rgba_equal (&edit->color, &edit->tried)))
    {
      mesh_color_edit_abandon (widget);
      return;
    }
  GdkRGBA color = edit->tried;
  mesh_color_edit_set_color (widget, &color, edit->has_shown ? &edit->shown : NULL);
  notify_change (widget, MESH_COLOR_EDIT_COMMITTED, &color);
}

static void
focus_left (GtkEventControllerFocus *focus, GtkWidget *widget)
{
  (void) focus;
  finish_editing (widget);
}

static void
pick (GtkButton *button, GtkWidget *widget)
{
  (void) button;
  finish_editing (widget);
  notify_change (widget, MESH_COLOR_EDIT_PICK, NULL);
}

static void
move_focus (GtkWidget *widget, gboolean down)
{
  GtkWidget *parent = gtk_widget_get_parent (widget);
  graphene_rect_t current;
  if (!parent || !gtk_widget_compute_bounds (widget, parent, &current))
    return;
  ColorEdit *nearest = NULL;
  float nearest_distance = G_MAXFLOAT;
  for (GtkWidget *child = gtk_widget_get_first_child (parent); child; child = gtk_widget_get_next_sibling (child))
    {
      ColorEdit *other = color_edit (child);
      graphene_rect_t bounds;
      if (!other || !gtk_widget_get_visible (child) || !gtk_widget_compute_bounds (child, parent, &bounds))
        continue;
      float distance = (bounds.origin.y - current.origin.y) * (down ? 1.0f : -1.0f);
      if (distance > 0 && distance < nearest_distance)
        {
          nearest = other;
          nearest_distance = distance;
        }
    }
  if (nearest)
    {
      gtk_widget_grab_focus (GTK_WIDGET (nearest->entry));
      gtk_editable_select_region (GTK_EDITABLE (nearest->entry), 0, -1);
    }
}

static gboolean
key_pressed (GtkEventControllerKey *keys, guint key, guint code, GdkModifierType modifiers, GtkWidget *widget)
{
  (void) keys;
  (void) code;
  if (modifiers & (GDK_SHIFT_MASK | GDK_CONTROL_MASK | GDK_ALT_MASK | GDK_META_MASK | GDK_SUPER_MASK))
    return FALSE;
  if (key == GDK_KEY_Return || key == GDK_KEY_KP_Enter)
    pick (NULL, widget);
  else if (key == GDK_KEY_Up || key == GDK_KEY_Down)
    move_focus (widget, key == GDK_KEY_Down);
  else
    return FALSE;
  return TRUE;
}

GtkWidget *
mesh_color_edit_new (void)
{
  GtkWidget *widget = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 6);
  ColorEdit *edit = g_new0 (ColorEdit, 1);
  edit->swatch = GTK_DRAWING_AREA (gtk_drawing_area_new ());
  gtk_drawing_area_set_content_width (edit->swatch, 32);
  gtk_drawing_area_set_content_height (edit->swatch, 32);
  gtk_drawing_area_set_draw_func (edit->swatch, draw_swatch, edit, NULL);
  gtk_box_append (GTK_BOX (widget), GTK_WIDGET (edit->swatch));
  edit->entry = GTK_ENTRY (gtk_entry_new ());
  gtk_editable_set_width_chars (GTK_EDITABLE (edit->entry), 8);
  gtk_box_append (GTK_BOX (widget), GTK_WIDGET (edit->entry));
  GtkWidget *button = gtk_button_new_with_label ("...");
  const gchar *tooltip = mesh_tr_context ("ColorEdit|", "Pick a color");
  gtk_widget_set_tooltip_text (button, tooltip);
  gtk_accessible_update_property (GTK_ACCESSIBLE (button), GTK_ACCESSIBLE_PROPERTY_LABEL, tooltip, -1);
  gtk_box_append (GTK_BOX (widget), button);
  g_object_set_data_full (G_OBJECT (widget), "mesh-color-edit", edit, g_free);

  GtkEventController *focus = gtk_event_controller_focus_new ();
  g_signal_connect_object (focus, "leave", G_CALLBACK (focus_left), widget, 0);
  gtk_widget_add_controller (GTK_WIDGET (edit->entry), focus);
  GtkEventController *keys = gtk_event_controller_key_new ();
  gtk_event_controller_set_propagation_phase (keys, GTK_PHASE_CAPTURE);
  g_signal_connect_object (keys, "key-pressed", G_CALLBACK (key_pressed), widget, 0);
  gtk_widget_add_controller (GTK_WIDGET (edit->entry), keys);
  g_signal_connect_object (edit->entry, "changed", G_CALLBACK (entry_changed), widget, 0);
  g_signal_connect_object (button, "clicked", G_CALLBACK (pick), widget, 0);
  return widget;
}

GtkEntry *
mesh_color_edit_entry (GtkWidget *widget)
{
  return color_edit (widget)->entry;
}

const GdkRGBA *
mesh_color_edit_color (GtkWidget *widget)
{
  ColorEdit *edit = color_edit (widget);
  return edit->has_color ? &edit->color : NULL;
}

void
mesh_color_edit_set_changed (GtkWidget *widget, MeshColorEditChanged changed, gpointer data)
{
  ColorEdit *edit = color_edit (widget);
  edit->changed = changed;
  edit->changed_data = data;
}
