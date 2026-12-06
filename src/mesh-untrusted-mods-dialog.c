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

#include "mesh-dialogs.h"

static void
trust_changed (GtkCheckButton *check, AdwAlertDialog *dialog)
{
  adw_alert_dialog_set_response_enabled (dialog, "install", gtk_check_button_get_active (check));
}

static gboolean
enable_check (gpointer data)
{
  GtkWidget *check = data;
  gtk_widget_set_sensitive (check, TRUE);
  return G_SOURCE_REMOVE;
}

static void
answer (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (GTask) task = data;
  const gchar *response = adw_alert_dialog_choose_finish (ADW_ALERT_DIALOG (source), result);
  if (!g_task_return_error_if_cancelled (task))
    g_task_return_boolean (task, g_strcmp0 (response, "install") == 0);
}

void
mesh_untrusted_mods_dialog_choose (GtkWidget *parent, const gchar *const *paths, GCancellable *cancel, GAsyncReadyCallback callback, gpointer data)
{
  g_autoptr (GTask) task = g_task_new (NULL, cancel, callback, data);
  if (g_task_return_error_if_cancelled (task))
    return;
  const gchar *body = C_ ("UntrustedModsDialog|", "This modpack contains code bundled in the archive or downloaded from a source other than Modrinth or CurseForge.");
  AdwAlertDialog *dialog = ADW_ALERT_DIALOG (adw_alert_dialog_new (C_ ("UntrustedModsDialog|", "Install Unverified Files?"), body));

  GtkWidget *content = gtk_box_new (GTK_ORIENTATION_VERTICAL, 12);
  GtkWidget *scroller = gtk_scrolled_window_new ();
  gtk_scrolled_window_set_policy (GTK_SCROLLED_WINDOW (scroller), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
  gtk_scrolled_window_set_max_content_height (GTK_SCROLLED_WINDOW (scroller), 180);
  gtk_scrolled_window_set_propagate_natural_height (GTK_SCROLLED_WINDOW (scroller), TRUE);
  GtkWidget *list = gtk_list_box_new ();
  gtk_widget_add_css_class (list, "boxed-list");
  gtk_list_box_set_selection_mode (GTK_LIST_BOX (list), GTK_SELECTION_NONE);
  for (guint i = 0; paths && paths[i]; ++i)
    {
      GtkWidget *label = gtk_label_new (paths[i]);
      gtk_label_set_xalign (GTK_LABEL (label), 0.0f);
      gtk_label_set_wrap (GTK_LABEL (label), TRUE);
      gtk_label_set_selectable (GTK_LABEL (label), TRUE);
      gtk_list_box_append (GTK_LIST_BOX (list), label);
    }
  gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (scroller), list);
  gtk_box_append (GTK_BOX (content), scroller);

  GtkLabel *label = GTK_LABEL (gtk_label_new (C_ ("UntrustedModsDialog|", "These files can run code on your computer. Continue only if you trust the modpack and its sources.")));
  gtk_label_set_wrap (label, TRUE);
  gtk_label_set_xalign (label, 0.0f);
  gtk_box_append (GTK_BOX (content), GTK_WIDGET (label));

  GtkWidget *check = gtk_check_button_new_with_label (C_ ("UntrustedModsDialog|", "I trust this modpack and its sources"));
  gtk_widget_set_sensitive (check, FALSE);
  gtk_box_append (GTK_BOX (content), check);
  adw_alert_dialog_set_extra_child (dialog, content);
  adw_alert_dialog_add_responses (dialog, "cancel", _ ("Cancel"),
                                  "install", C_ ("UntrustedModsDialog|", "Install Anyway"), NULL);
  adw_alert_dialog_set_response_appearance (dialog, "install", ADW_RESPONSE_DESTRUCTIVE);
  adw_alert_dialog_set_close_response (dialog, "cancel");
  adw_alert_dialog_set_default_response (dialog, "cancel");
  adw_alert_dialog_set_response_enabled (dialog, "install", FALSE);
  g_signal_connect_object (check, "toggled", G_CALLBACK (trust_changed), dialog, 0);
  g_timeout_add_full (G_PRIORITY_DEFAULT, 3000, enable_check, g_object_ref (check), g_object_unref);
  adw_alert_dialog_choose (dialog, parent, cancel, answer, g_steal_pointer (&task));
}

gboolean
mesh_untrusted_mods_dialog_finish (GAsyncResult *result, GError **error)
{
  return g_task_propagate_boolean (G_TASK (result), error);
}
