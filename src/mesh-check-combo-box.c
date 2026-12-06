/*
 * MeshMC - Minecraft Launcher
 * Copyright (C) 2026 Mehmet Samet Duman
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License along
 * with this program; if not, write to the Free Software Foundation, Inc.,
 * 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.
 */

#include "mesh-widgets.h"

typedef struct
{
  GtkBox *options;
  gchar *placeholder;
  gchar *separator;
  void (*changed) (GtkWidget *, const gchar *const *, gpointer);
  gpointer changed_data;
  gboolean updating;
} CheckCombo;

static CheckCombo *
check_combo (GtkWidget *widget)
{
  return g_object_get_data (G_OBJECT (widget), "mesh-check-combo");
}

static void
check_combo_free (gpointer data)
{
  CheckCombo *combo = data;
  g_free (combo->placeholder);
  g_free (combo->separator);
  g_free (combo);
}

GStrv
mesh_check_combo_box_checked (GtkWidget *widget)
{
  CheckCombo *combo = check_combo (widget);
  GPtrArray *checked = g_ptr_array_new_with_free_func (g_free);
  for (GtkWidget *child = gtk_widget_get_first_child (GTK_WIDGET (combo->options)); child;
       child = gtk_widget_get_next_sibling (child))
    if (gtk_check_button_get_active (GTK_CHECK_BUTTON (child)))
      g_ptr_array_add (checked, g_strdup (gtk_check_button_get_label (GTK_CHECK_BUTTON (child))));
  g_ptr_array_add (checked, NULL);
  return (GStrv) g_ptr_array_free (checked, FALSE);
}

static void
update_summary (GtkWidget *widget, const gchar *const *checked)
{
  CheckCombo *combo = check_combo (widget);
  g_autofree gchar *text = checked[0] ? g_strjoinv (combo->separator, (GStrv) checked) : NULL;
  gtk_menu_button_set_label (GTK_MENU_BUTTON (widget), text ? text : combo->placeholder);
}

static void
finish_update (GtkWidget *widget, const gchar *const *before)
{
  CheckCombo *combo = check_combo (widget);
  g_auto (GStrv) after = mesh_check_combo_box_checked (widget);
  update_summary (widget, (const gchar *const *) after);
  if (combo->changed && (!before || !g_strv_equal (before, (const gchar *const *) after)))
    combo->changed (widget, (const gchar *const *) after, combo->changed_data);
}

static void
toggled (GtkCheckButton *button, GtkWidget *widget)
{
  (void) button;
  if (!check_combo (widget)->updating)
    finish_update (widget, NULL);
}

GtkWidget *
mesh_check_combo_box_new (const gchar *placeholder)
{
  GtkWidget *widget = gtk_menu_button_new ();
  CheckCombo *combo = g_new0 (CheckCombo, 1);
  combo->placeholder = g_strdup (placeholder ? placeholder : "");
  combo->separator = g_strdup (", ");
  combo->options = GTK_BOX (gtk_box_new (GTK_ORIENTATION_VERTICAL, 3));
  gtk_widget_set_margin_top (GTK_WIDGET (combo->options), 6);
  gtk_widget_set_margin_bottom (GTK_WIDGET (combo->options), 6);
  gtk_widget_set_margin_start (GTK_WIDGET (combo->options), 6);
  gtk_widget_set_margin_end (GTK_WIDGET (combo->options), 6);
  GtkWidget *pop = gtk_popover_new ();
  GtkWidget *scroller = gtk_scrolled_window_new ();
  gtk_scrolled_window_set_policy (GTK_SCROLLED_WINDOW (scroller), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
  gtk_scrolled_window_set_propagate_natural_height (GTK_SCROLLED_WINDOW (scroller), TRUE);
  gtk_scrolled_window_set_propagate_natural_width (GTK_SCROLLED_WINDOW (scroller), TRUE);
  gtk_scrolled_window_set_max_content_height (GTK_SCROLLED_WINDOW (scroller), 360);
  gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (scroller), GTK_WIDGET (combo->options));
  gtk_popover_set_child (GTK_POPOVER (pop), scroller);
  gtk_menu_button_set_popover (GTK_MENU_BUTTON (widget), pop);
  gtk_menu_button_set_label (GTK_MENU_BUTTON (widget), combo->placeholder);
  gtk_menu_button_set_always_show_arrow (GTK_MENU_BUTTON (widget), TRUE);
  g_object_set_data_full (G_OBJECT (widget), "mesh-check-combo", combo, check_combo_free);
  return widget;
}

void
mesh_check_combo_box_set_items (GtkWidget *widget, const gchar *const *items)
{
  CheckCombo *combo = check_combo (widget);
  g_auto (GStrv) before = mesh_check_combo_box_checked (widget);
  GtkWidget *child;
  while ((child = gtk_widget_get_first_child (GTK_WIDGET (combo->options))))
    gtk_box_remove (combo->options, child);
  for (guint i = 0; items && items[i]; ++i)
    {
      GtkWidget *button = gtk_check_button_new_with_label (items[i]);
      gtk_check_button_set_active (GTK_CHECK_BUTTON (button), g_strv_contains ((const gchar *const *) before, items[i]));
      g_signal_connect_object (button, "toggled", G_CALLBACK (toggled), widget, 0);
      gtk_box_append (combo->options, button);
    }
  finish_update (widget, (const gchar *const *) before);
}

void
mesh_check_combo_box_set_checked (GtkWidget *widget, const gchar *const *items)
{
  CheckCombo *combo = check_combo (widget);
  g_auto (GStrv) before = mesh_check_combo_box_checked (widget);
  combo->updating = TRUE;
  for (GtkWidget *child = gtk_widget_get_first_child (GTK_WIDGET (combo->options)); child;
       child = gtk_widget_get_next_sibling (child))
    gtk_check_button_set_active (GTK_CHECK_BUTTON (child),
                                 items && g_strv_contains (items, gtk_check_button_get_label (GTK_CHECK_BUTTON (child))));
  combo->updating = FALSE;
  finish_update (widget, (const gchar *const *) before);
}

void
mesh_check_combo_box_set_text (GtkWidget *widget, const gchar *placeholder, const gchar *separator)
{
  CheckCombo *combo = check_combo (widget);
  g_set_str (&combo->placeholder, placeholder ? placeholder : "");
  g_set_str (&combo->separator, separator ? separator : ", ");
  g_auto (GStrv) checked = mesh_check_combo_box_checked (widget);
  update_summary (widget, (const gchar *const *) checked);
}

void
mesh_check_combo_box_set_changed (GtkWidget *widget, void (*changed) (GtkWidget *, const gchar *const *, gpointer), gpointer data)
{
  CheckCombo *combo = check_combo (widget);
  combo->changed = changed;
  combo->changed_data = data;
}
