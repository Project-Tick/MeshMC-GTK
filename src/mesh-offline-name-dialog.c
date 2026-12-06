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
name_changed (GtkEditable *entry, AdwAlertDialog *dialog)
{
  adw_alert_dialog_set_response_enabled (dialog, "ok", *gtk_editable_get_text (entry) != '\0');
}

static void
accepted (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (GTask) task = data;
  AdwAlertDialog *dialog = ADW_ALERT_DIALOG (source);
  const gchar *response = adw_alert_dialog_choose_finish (dialog, result);
  if (g_task_return_error_if_cancelled (task))
    return;

  if (g_strcmp0 (response, "ok") == 0)
    {
      GtkEditable *entry = GTK_EDITABLE (adw_alert_dialog_get_extra_child (dialog));
      g_task_return_pointer (task, g_strdup (gtk_editable_get_text (entry)), g_free);
    }
  else
    {
      g_task_set_task_data (task, GINT_TO_POINTER (g_strcmp0 (response, "retry") == 0), NULL);
      g_task_return_pointer (task, NULL, NULL);
    }
}

void
mesh_offline_name_dialog_choose (GtkWidget *parent, const gchar *current_name, GCancellable *cancel, GAsyncReadyCallback callback, gpointer data)
{
  g_autoptr (GTask) task = g_task_new (NULL, cancel, callback, data);
  if (g_task_return_error_if_cancelled (task))
    return;
  const gchar *context = "OfflineNameDialog|";
  const gchar *prompt = g_dpgettext2 (GETTEXT_PACKAGE, context, "Choose your offline mode player name.");
  AdwAlertDialog *dialog = ADW_ALERT_DIALOG (adw_alert_dialog_new (g_dpgettext2 (GETTEXT_PACKAGE, context, "Player name"), prompt));
  GtkWidget *entry = gtk_entry_new ();
  gtk_editable_set_text (GTK_EDITABLE (entry), current_name ? current_name : "");
  gtk_accessible_update_property (GTK_ACCESSIBLE (entry), GTK_ACCESSIBLE_PROPERTY_LABEL, prompt, -1);
  adw_alert_dialog_set_extra_child (dialog, entry);
  adw_alert_dialog_add_responses (dialog, "retry", g_dpgettext2 (GETTEXT_PACKAGE, context, "Retry Online"),
                                  "cancel", _ ("Cancel"), "ok", _ ("OK"), NULL);
  adw_alert_dialog_set_close_response (dialog, "cancel");
  adw_alert_dialog_set_default_response (dialog, "ok");
  adw_alert_dialog_set_response_appearance (dialog, "ok", ADW_RESPONSE_SUGGESTED);
  name_changed (GTK_EDITABLE (entry), dialog);
  g_signal_connect_object (entry, "changed", G_CALLBACK (name_changed), dialog, 0);
  adw_dialog_set_focus (ADW_DIALOG (dialog), entry);
  gtk_entry_set_activates_default (GTK_ENTRY (entry), TRUE);
  adw_alert_dialog_choose (dialog, parent, cancel, accepted, g_steal_pointer (&task));
}

gchar *
mesh_offline_name_dialog_finish (GAsyncResult *result, gboolean *retry_online, GError **error)
{
  if (retry_online)
    *retry_online = GPOINTER_TO_INT (g_task_get_task_data (G_TASK (result)));
  return g_task_propagate_pointer (G_TASK (result), error);
}
