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

#include <adwaita.h>

#include "mesh-ui.h"

typedef struct
{
  GtkWidget *pages;
  MeshSettings *settings;
  gboolean closing;
  gchar *geometry_key;
} PageDialog;

static void
free_dialog (gpointer data)
{
  PageDialog *view = data;
  g_clear_object (&view->settings);
  g_free (view->geometry_key);
  g_free (view);
}

static void
show_error (GtkWidget *parent, const GError *error)
{
  if (!error)
    return;
  AdwAlertDialog *dialog = ADW_ALERT_DIALOG (adw_alert_dialog_new (_ ("Error"), error->message));
  adw_alert_dialog_add_response (dialog, "close", _ ("Close"));
  adw_alert_dialog_set_close_response (dialog, "close");
  adw_dialog_present (ADW_DIALOG (dialog), parent);
}

static gboolean
close_requested (GtkWindow *window, PageDialog *view)
{
  if (view->closing)
    return FALSE;
  if (mesh_gui_close_visible_dialog (window))
    return TRUE;
  g_autoptr (GError) error = NULL;
  if (!mesh_page_container_prepare_close (view->pages, &error))
    {
      show_error (GTK_WIDGET (window), error);
      return TRUE;
    }
  view->closing = TRUE;
  if (!mesh_gui_save_window_geometry (window, view->settings, view->geometry_key, &error))
    g_warning ("Could not save dialog size: %s", error->message);
  return FALSE;
}

static gboolean
page_close_requested (GtkWidget *pages, gpointer data)
{
  (void) pages;
  GtkWindow *window = data;
  PageDialog *view = g_object_get_data (G_OBJECT (window), "mesh-page-dialog");
  g_autoptr (GtkWindow) hold = g_object_ref (window);
  gtk_window_close (window);
  return view->closing;
}

static void
help_clicked (GtkButton *button, GtkWidget *pages)
{
  g_autoptr (GError) error = NULL;
  if (!mesh_page_container_help (pages, &error))
    show_error (GTK_WIDGET (button), error);
}

static gboolean
on_key (GtkEventControllerKey *controller, guint keyval, guint keycode, GdkModifierType modifiers, GtkWindow *window)
{
  (void) controller;
  (void) keycode;
  if (keyval != GDK_KEY_Escape || (modifiers & (GDK_SHIFT_MASK | GDK_CONTROL_MASK | GDK_ALT_MASK)))
    return FALSE;
  gtk_window_close (window);
  return TRUE;
}

GtkWindow *
mesh_page_dialog_new_full (GtkWindow *parent, const gchar *title, MeshSettings *settings, const MeshPageSpec *pages, gsize count, const gchar *default_id, const gchar *geometry_key)
{
  GtkWindow *window = GTK_WINDOW (adw_window_new ());
  gtk_window_set_title (window, title ? title : "");
  gtk_window_set_transient_for (window, parent);
  gtk_window_set_destroy_with_parent (window, TRUE);
  gtk_window_set_default_size (window, 700, 500);

  PageDialog *view = g_new0 (PageDialog, 1);
  view->settings = settings ? g_object_ref (settings) : NULL;
  view->geometry_key = g_strdup (geometry_key);
  AdwHeaderBar *header;
  if (count > 1)
    view->pages = mesh_page_container_new_navigation (window, title, &header);
  else
    {
      view->pages = mesh_page_container_new ();
      GtkWidget *toolbar = adw_toolbar_view_new ();
      header = ADW_HEADER_BAR (adw_header_bar_new ());
      adw_toolbar_view_add_top_bar (ADW_TOOLBAR_VIEW (toolbar), GTK_WIDGET (header));
      adw_toolbar_view_set_content (ADW_TOOLBAR_VIEW (toolbar), view->pages);
      adw_window_set_content (ADW_WINDOW (window), toolbar);
      gtk_widget_set_margin_start (view->pages, 12);
      gtk_widget_set_margin_end (view->pages, 12);
      gtk_widget_set_margin_top (view->pages, 12);
      gtk_widget_set_margin_bottom (view->pages, 12);
    }
  if (count > 1)
    adw_window_set_content (ADW_WINDOW (window), view->pages);
  MeshThemeManager *themes = mesh_gui_window_theme (parent);
  mesh_gui_set_window_theme (window, themes);
  mesh_page_container_set_theme (view->pages, themes);
  g_object_set_data_full (G_OBJECT (window), "mesh-page-dialog", view, free_dialog);
  mesh_page_container_set_callbacks (view->pages, NULL, page_close_requested, window);

  GtkWidget *help = gtk_button_new_from_icon_name ("help-browser-symbolic");
  gtk_widget_set_tooltip_text (help, _ ("Help"));
  gtk_accessible_update_property (GTK_ACCESSIBLE (help), GTK_ACCESSIBLE_PROPERTY_LABEL, _ ("Help"), -1);
  adw_header_bar_pack_end (header, help);
  g_signal_connect (window, "close-request", G_CALLBACK (close_requested), view);
  g_signal_connect_object (help, "clicked", G_CALLBACK (help_clicked), view->pages, 0);
  GtkEventController *keys = gtk_event_controller_key_new ();
  g_signal_connect_object (keys, "key-pressed", G_CALLBACK (on_key), window, 0);
  gtk_widget_add_controller (GTK_WIDGET (window), keys);

  for (gsize i = 0; i < count; ++i)
    mesh_page_container_add (view->pages, &pages[i]);
  mesh_page_container_select (view->pages, default_id);
  mesh_gui_restore_window_geometry (window, settings, geometry_key);
  return window;
}

GtkWindow *
mesh_page_dialog_new (GtkWindow *parent, const gchar *title, MeshSettings *settings, const MeshPageSpec *pages, gsize count, const gchar *default_id)
{
  return mesh_page_dialog_new_full (parent, title, settings, pages, count, default_id, "PagedGeometry");
}

GtkWidget *
mesh_page_dialog_container (GtkWindow *window)
{
  PageDialog *view = g_object_get_data (G_OBJECT (window), "mesh-page-dialog");
  return view->pages;
}
