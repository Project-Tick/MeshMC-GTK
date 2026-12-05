#include <adwaita.h>

#include "mesh-widgets.h"

#define ACTION_ITEM_KEY "mesh-wide-bar-action"
#define SEPARATOR_KEY "mesh-wide-bar-separator"

GtkWidget *
mesh_wide_bar_new_side (GtkBox *page, GtkWidget *content, const gchar *name)
{
  GtkWidget *bar = gtk_box_new (GTK_ORIENTATION_VERTICAL, 1);
  gtk_widget_set_name (bar, name);
  gtk_widget_add_css_class (bar, "toolbar");
  gtk_widget_add_css_class (bar, "mesh-instance-toolbar");
  GtkWidget *scroll = gtk_scrolled_window_new ();
  gtk_scrolled_window_set_policy (GTK_SCROLLED_WINDOW (scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
  gtk_scrolled_window_set_propagate_natural_width (GTK_SCROLLED_WINDOW (scroll), TRUE);
  gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (scroll), bar);
  gtk_widget_set_hexpand (content, TRUE);
  gtk_box_append (page, content);
  gtk_box_append (page, scroll);
  return bar;
}

GtkWidget *
mesh_wide_bar_add_action (GtkWidget *bar, const gchar *label, const gchar *icon_name, const gchar *tooltip, const gchar *detailed_action, gboolean toggle, GMenuModel *menu)
{
  GtkWidget *button;
  if (menu)
    {
      button = adw_split_button_new ();
      adw_split_button_set_menu_model (ADW_SPLIT_BUTTON (button), menu);
    }
  else
    button = toggle ? gtk_toggle_button_new () : gtk_button_new ();

  if (icon_name && *icon_name)
    {
      GtkWidget *content = adw_button_content_new ();
      adw_button_content_set_label (ADW_BUTTON_CONTENT (content), label);
      adw_button_content_set_icon_name (ADW_BUTTON_CONTENT (content), icon_name);
      if (menu)
        adw_split_button_set_child (ADW_SPLIT_BUTTON (button), content);
      else
        gtk_button_set_child (GTK_BUTTON (button), content);
    }
  else if (menu)
    adw_split_button_set_label (ADW_SPLIT_BUTTON (button), label);
  else
    gtk_button_set_label (GTK_BUTTON (button), label);
  gtk_actionable_set_detailed_action_name (GTK_ACTIONABLE (button), detailed_action);
  gtk_widget_set_tooltip_text (button, tooltip);
  gtk_widget_set_hexpand (button, TRUE);
  gtk_box_append (GTK_BOX (bar), button);

  GMenuItem *item = g_menu_item_new (label, detailed_action);
  if (icon_name && *icon_name)
    {
      g_autoptr (GIcon) icon = g_themed_icon_new (icon_name);
      g_menu_item_set_icon (item, icon);
    }
  g_object_set_data_full (G_OBJECT (button), ACTION_ITEM_KEY, item, g_object_unref);
  return button;
}

void
mesh_wide_bar_set_action_icon (GtkWidget *button, GIcon *icon)
{
  GMenuItem *item = g_object_get_data (G_OBJECT (button), ACTION_ITEM_KEY);
  g_autofree gchar *label = NULL;
  g_menu_item_get_attribute (item, G_MENU_ATTRIBUTE_LABEL, "s", &label);
  if (icon)
    g_menu_item_set_icon (item, icon);
  else
    g_menu_item_set_attribute_value (item, G_MENU_ATTRIBUTE_ICON, NULL);
  if (!icon)
    {
      gtk_button_set_label (GTK_BUTTON (button), label);
      return;
    }
  GtkWidget *content = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 6);
  gtk_widget_set_halign (content, GTK_ALIGN_CENTER);
  GtkWidget *image = gtk_image_new_from_gicon (icon);
  gtk_image_set_pixel_size (GTK_IMAGE (image), 16);
  gtk_box_append (GTK_BOX (content), image);
  gtk_box_append (GTK_BOX (content), gtk_label_new (label));
  gtk_button_set_child (GTK_BUTTON (button), content);
}

void
mesh_wide_bar_add_separator (GtkWidget *bar)
{
  GtkOrientation orientation = gtk_orientable_get_orientation (GTK_ORIENTABLE (bar));
  GtkWidget *separator = gtk_separator_new (orientation == GTK_ORIENTATION_HORIZONTAL ? GTK_ORIENTATION_VERTICAL : GTK_ORIENTATION_HORIZONTAL);
  g_object_set_data (G_OBJECT (separator), SEPARATOR_KEY, GINT_TO_POINTER (1));
  gtk_box_append (GTK_BOX (bar), separator);
}

void
mesh_wide_bar_insert_spacer (GtkWidget *bar, GtkWidget *before)
{
  if (gtk_widget_get_parent (before) != bar)
    return;
  GtkWidget *space = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 0);
  gtk_widget_set_vexpand (space, TRUE);
  g_object_set_data (G_OBJECT (space), SEPARATOR_KEY, GINT_TO_POINTER (1));
  gtk_box_insert_child_after (GTK_BOX (bar), space, gtk_widget_get_prev_sibling (before));
}

GMenuModel *
mesh_wide_bar_create_context_menu (GtkWidget *bar)
{
  GMenu *menu = g_menu_new ();
  g_autoptr (GMenu) section = g_menu_new ();
  for (GtkWidget *child = gtk_widget_get_first_child (bar); child; child = gtk_widget_get_next_sibling (child))
    {
      GMenuItem *item = g_object_get_data (G_OBJECT (child), ACTION_ITEM_KEY);
      if (item && gtk_widget_get_visible (child))
        g_menu_append_item (section, item);
      else if (g_object_get_data (G_OBJECT (child), SEPARATOR_KEY) &&
               g_menu_model_get_n_items (G_MENU_MODEL (section)))
        {
          g_menu_append_section (menu, NULL, G_MENU_MODEL (section));
          g_clear_object (&section);
          section = g_menu_new ();
        }
    }
  if (g_menu_model_get_n_items (G_MENU_MODEL (section)))
    g_menu_append_section (menu, NULL, G_MENU_MODEL (section));
  return G_MENU_MODEL (menu);
}
