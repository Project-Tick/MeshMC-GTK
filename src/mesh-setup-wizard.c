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

#include "mesh-config.h"
#include "mesh-dialogs.h"
#include "mesh-settings-page.h"
#include "mesh-wizard.h"

typedef struct
{
  GtkWindow *window;
  GtkWidget *java, *finish, *refresh;
  MeshSettings *settings;
  gboolean checking, closed;
  void (*finished) (gpointer);
  gpointer data;
} Wizard;

static void
set_checking (Wizard *wizard, gboolean checking)
{
  wizard->checking = checking;
  gtk_widget_set_sensitive (wizard->finish, !checking);
  gtk_widget_set_sensitive (wizard->refresh, !checking);
}

static gboolean
close_requested (GtkWindow *window, Wizard *wizard)
{
  (void) window;
  if (!wizard->closed)
    {
      wizard->closed = TRUE;
      if (wizard->finished)
        wizard->finished (wizard->data);
    }
  return FALSE;
}

static void
java_validated (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (GtkWindow) window = data;
  Wizard *wizard = g_object_get_data (G_OBJECT (window), "mesh-wizard");
  if (wizard->closed)
    return;
  set_checking (wizard, FALSE);
  GtkWidget *widget = GTK_WIDGET (source);
  g_autoptr (GError) error = NULL;
  MeshJavaValidation validation = mesh_java_settings_widget_validate_finish (widget, result, &error);
  if (validation != MESH_JAVA_VALIDATE_BLOCKED)
    {
      gint min, max, permgen;
      mesh_java_settings_widget_memory (widget, &min, &max, &permgen);
      MeshSettings *settings = wizard->settings;
      if ((validation != MESH_JAVA_VALIDATE_READY || write_setting (settings, "JavaPath",
                                                                    g_variant_new_string (mesh_java_settings_widget_path (widget)), &error)) &&
          write_setting (settings, "MinMemAlloc", g_variant_new_int32 (min), &error) &&
          write_setting (settings, "MaxMemAlloc", g_variant_new_int32 (max), &error) &&
          (permgen > 0 ? write_setting (settings, "PermGen", g_variant_new_int32 (permgen), &error) : mesh_settings_reset (settings, "PermGen", &error)))
        gtk_window_close (wizard->window);
    }
  if (error)
    mesh_custom_message_box_show (GTK_WIDGET (window), _ ("Error"), error->message);
}

static void
finish_clicked (GtkButton *button, Wizard *wizard)
{
  (void) button;
  if (wizard->checking)
    return;
  set_checking (wizard, TRUE);
  mesh_java_settings_widget_validate_async (wizard->java, NULL, java_validated, g_object_ref (wizard->window));
}

static void
refresh_clicked (GtkButton *button, Wizard *wizard)
{
  (void) button;
  mesh_java_settings_widget_refresh (wizard->java);
}

static void
wizard_free (gpointer data)
{
  Wizard *wizard = data;
  g_object_unref (wizard->settings);
  g_free (wizard);
}

GtkWindow *
mesh_setup_wizard_new (GtkApplication *app, MeshSettings *settings, MeshJavaInstallList *runtimes, const gchar *jar, const gchar *directory, gint ram, void (*finished) (gpointer), gpointer data)
{
  g_autofree gchar *host = setting_string (settings, "LastHostname");
  g_autofree gchar *java_path = setting_string (settings, "JavaPath");
  g_autofree gchar *executable = mesh_fs_resolve_executable (java_path);
  if (executable && g_strcmp0 (host, g_get_host_name ()) == 0)
    return NULL;
  if (g_strcmp0 (host, g_get_host_name ()) != 0)
    write_setting (settings, "LastHostname", g_variant_new_string (g_get_host_name ()), NULL);

  GtkWindow *window = GTK_WINDOW (adw_application_window_new (app));
  gtk_window_set_default_size (window, 615, 659);
  Wizard *wizard = g_new0 (Wizard, 1);
  wizard->window = window;
  wizard->settings = g_object_ref (settings);
  wizard->finished = finished;
  wizard->data = data;
  g_object_set_data_full (G_OBJECT (window), "mesh-wizard", wizard, wizard_free);

  wizard->java = mesh_java_settings_widget_new (runtimes, jar, directory, ram,
                                                setting_integer (settings, "MinMemAlloc"),
                                                setting_integer (settings, "MaxMemAlloc"),
                                                setting_integer (settings, "PermGen"));
  const gchar *args[] = { mesh_build_config.launcher_name, NULL };
  g_autofree gchar *title = mesh_format (C_ ("SetupWizard|", "%1 Quick Setup"), args);
  gtk_window_set_title (window, title);

  GtkWidget *toolbar = adw_toolbar_view_new ();
  AdwHeaderBar *header = ADW_HEADER_BAR (adw_header_bar_new ());
  adw_toolbar_view_add_top_bar (ADW_TOOLBAR_VIEW (toolbar), GTK_WIDGET (header));
  wizard->refresh = gtk_button_new_from_icon_name ("view-refresh-symbolic");
  const gchar *refresh_label = C_ ("SetupWizard|", "Refresh");
  gtk_widget_set_tooltip_text (wizard->refresh, refresh_label);
  gtk_accessible_update_property (GTK_ACCESSIBLE (wizard->refresh), GTK_ACCESSIBLE_PROPERTY_LABEL, refresh_label, -1);
  adw_header_bar_pack_end (header, wizard->refresh);

  GtkWidget *body = gtk_box_new (GTK_ORIENTATION_VERTICAL, 12);
  gtk_widget_set_margin_top (body, 18);
  gtk_widget_set_margin_bottom (body, 18);
  gtk_widget_set_margin_start (body, 18);
  gtk_widget_set_margin_end (body, 18);
  GtkWidget *heading = gtk_label_new (C_ ("JavaWizardPage|", "Java"));
  gtk_widget_add_css_class (heading, "title-1");
  gtk_label_set_xalign (GTK_LABEL (heading), 0);
  gtk_box_append (GTK_BOX (body), heading);
  GtkWidget *subtitle = gtk_label_new (C_ ("JavaWizardPage|", "Minecraft needs Java to run. Select an installed version or browse for a Java executable."));
  gtk_label_set_wrap (GTK_LABEL (subtitle), TRUE);
  gtk_label_set_xalign (GTK_LABEL (subtitle), 0);
  gtk_box_append (GTK_BOX (body), subtitle);
  gtk_widget_set_vexpand (wizard->java, TRUE);
  gtk_box_append (GTK_BOX (body), wizard->java);
  GtkWidget *scroller = gtk_scrolled_window_new ();
  gtk_scrolled_window_set_policy (GTK_SCROLLED_WINDOW (scroller), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
  gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (scroller), body);

  GtkWidget *buttons = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 6);
  gtk_widget_set_halign (buttons, GTK_ALIGN_END);
  gtk_widget_set_margin_top (buttons, 12);
  gtk_widget_set_margin_bottom (buttons, 12);
  gtk_widget_set_margin_start (buttons, 18);
  gtk_widget_set_margin_end (buttons, 18);
  GtkWidget *later = gtk_button_new_with_label (C_ ("SetupWizard|", "Set Up Later"));
  wizard->finish = gtk_button_new_with_label (C_ ("SetupWizard|", "Finish"));
  gtk_widget_add_css_class (wizard->finish, "suggested-action");
  gtk_box_append (GTK_BOX (buttons), later);
  gtk_box_append (GTK_BOX (buttons), wizard->finish);

  adw_toolbar_view_set_content (ADW_TOOLBAR_VIEW (toolbar), scroller);
  adw_toolbar_view_add_bottom_bar (ADW_TOOLBAR_VIEW (toolbar), buttons);
  adw_application_window_set_content (ADW_APPLICATION_WINDOW (window), toolbar);
  gtk_window_set_default_widget (window, wizard->finish);
  g_signal_connect (wizard->finish, "clicked", G_CALLBACK (finish_clicked), wizard);
  g_signal_connect (wizard->refresh, "clicked", G_CALLBACK (refresh_clicked), wizard);
  g_signal_connect_object (later, "clicked", G_CALLBACK (gtk_window_close), window, G_CONNECT_SWAPPED);
  g_signal_connect (window, "close-request", G_CALLBACK (close_requested), wizard);
  return window;
}
