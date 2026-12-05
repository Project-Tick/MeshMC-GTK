#include "mesh-widgets.h"

typedef struct
{
  GtkListBox *list;
  gchar *selected;
  MeshThemeRowChanged changed;
  MeshThemeRowMenu menu;
  gpointer data;
  gboolean updating;
} ThemeRows;

static ThemeRows *
theme_rows (GtkWidget *widget)
{
  return g_object_get_data (G_OBJECT (widget), "mesh-theme-rows");
}

static void
theme_rows_free (gpointer data)
{
  ThemeRows *rows = data;
  g_free (rows->selected);
  g_free (rows);
}

static const gchar *
row_id (GtkListBoxRow *row)
{
  return row ? g_object_get_data (G_OBJECT (row), "mesh-theme-id") : NULL;
}

static void
row_selected (GtkListBox *list, GtkListBoxRow *row, GtkWidget *widget)
{
  (void) list;
  ThemeRows *rows = theme_rows (widget);
  const gchar *id = row_id (row);
  if (rows->updating || !id || !g_set_str (&rows->selected, id))
    return;
  if (rows->changed)
    rows->changed (widget, rows->selected, rows->data);
}

static void
row_menu (GtkGestureClick *gesture, gint presses, gdouble x, gdouble y, GtkWidget *widget)
{
  ThemeRows *rows = theme_rows (widget);
  GtkListBoxRow *row = GTK_LIST_BOX_ROW (gtk_event_controller_get_widget (GTK_EVENT_CONTROLLER (gesture)));
  if (presses == 1 && rows->menu)
    {
      const GdkRectangle rectangle = { (gint) x, (gint) y, 1, 1 };
      rows->menu (widget, row_id (row), GTK_WIDGET (row), &rectangle, rows->data);
      gtk_gesture_set_state (GTK_GESTURE (gesture), GTK_EVENT_SEQUENCE_CLAIMED);
    }
}

GtkWidget *
mesh_theme_rows_new (void)
{
  GtkWidget *widget = gtk_scrolled_window_new ();
  ThemeRows *rows = g_new0 (ThemeRows, 1);
  rows->list = GTK_LIST_BOX (gtk_list_box_new ());
  gtk_list_box_set_selection_mode (rows->list, GTK_SELECTION_SINGLE);
  gtk_widget_add_css_class (GTK_WIDGET (rows->list), "boxed-list");
  gtk_scrolled_window_set_policy (GTK_SCROLLED_WINDOW (widget), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
  gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (widget), GTK_WIDGET (rows->list));
  gtk_widget_set_vexpand (widget, TRUE);
  g_object_set_data_full (G_OBJECT (widget), "mesh-theme-rows", rows, theme_rows_free);
  g_signal_connect_object (rows->list, "row-selected", G_CALLBACK (row_selected), widget, 0);
  return widget;
}

void
mesh_theme_rows_set_selected (GtkWidget *widget, const gchar *id)
{
  ThemeRows *rows = theme_rows (widget);
  g_set_str (&rows->selected, id);
  rows->updating = TRUE;
  GtkListBoxRow *selected = NULL;
  for (GtkWidget *child = gtk_widget_get_first_child (GTK_WIDGET (rows->list)); child;
       child = gtk_widget_get_next_sibling (child))
    if (g_strcmp0 (row_id (GTK_LIST_BOX_ROW (child)), id) == 0)
      {
        selected = GTK_LIST_BOX_ROW (child);
        break;
      }
  gtk_list_box_select_row (rows->list, selected);
  if (selected)
    {
      graphene_rect_t bounds;
      if (gtk_widget_compute_bounds (GTK_WIDGET (selected), GTK_WIDGET (rows->list), &bounds))
        {
          GtkAdjustment *vertical = gtk_scrolled_window_get_vadjustment (GTK_SCROLLED_WINDOW (widget));
          gtk_adjustment_clamp_page (vertical, bounds.origin.y, bounds.origin.y + bounds.size.height);
        }
    }
  rows->updating = FALSE;
}

const gchar *
mesh_theme_rows_selected (GtkWidget *widget)
{
  return theme_rows (widget)->selected;
}

void
mesh_theme_rows_set_entries (GtkWidget *widget, const MeshThemeRowSpec *entries, gsize length)
{
  ThemeRows *rows = theme_rows (widget);
  rows->updating = TRUE;
  GtkWidget *child;
  while ((child = gtk_widget_get_first_child (GTK_WIDGET (rows->list))))
    gtk_list_box_remove (rows->list, child);
  for (gsize i = 0; i < length; ++i)
    {
      const MeshThemeRowSpec *spec = &entries[i];
      GtkWidget *row = gtk_list_box_row_new ();
      GtkWidget *picture = spec->preview ? spec->preview : gtk_image_new ();
      GtkWidget *content = mesh_detail_row_delegate_new (picture, spec->title, spec->details);
      gtk_list_box_row_set_child (GTK_LIST_BOX_ROW (row), content);
      gtk_list_box_row_set_selectable (GTK_LIST_BOX_ROW (row), spec->selectable);
      if (!spec->selectable)
        gtk_widget_set_opacity (content, 0.4);
      g_object_set_data_full (G_OBJECT (row), "mesh-theme-id", g_strdup (spec->id), g_free);
      GtkGesture *context = gtk_gesture_click_new ();
      gtk_gesture_single_set_button (GTK_GESTURE_SINGLE (context), GDK_BUTTON_SECONDARY);
      g_signal_connect_object (context, "pressed", G_CALLBACK (row_menu), widget, 0);
      gtk_widget_add_controller (row, GTK_EVENT_CONTROLLER (context));
      gtk_list_box_append (rows->list, row);
    }
  mesh_theme_rows_set_selected (widget, rows->selected);
}

void
mesh_theme_rows_set_callbacks (GtkWidget *widget, MeshThemeRowChanged changed, MeshThemeRowMenu menu, gpointer data)
{
  ThemeRows *rows = theme_rows (widget);
  rows->changed = changed;
  rows->menu = menu;
  rows->data = data;
}

GtkWidget *
mesh_icon_theme_selection_widget_new (void)
{
  return mesh_theme_rows_new ();
}

GtkWidget *
mesh_icon_theme_selection_widget_preview (GdkPaintable *const *samples, gsize count)
{
  GtkWidget *box = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 6);
  for (guint i = 0; i < 6; ++i)
    {
      GtkWidget *icon = gtk_image_new_from_paintable (i < count ? samples[i] : NULL);
      gtk_widget_set_size_request (icon, 24, 24);
      gtk_image_set_pixel_size (GTK_IMAGE (icon), 24);
      gtk_box_append (GTK_BOX (box), icon);
    }
  return box;
}
