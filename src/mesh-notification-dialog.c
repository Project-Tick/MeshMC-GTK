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

typedef struct
{
  gint remaining;
  guint timer;
} NotificationCountdown;

static void
countdown_free (gpointer data)
{
  NotificationCountdown *countdown = data;
  if (countdown->timer)
    g_source_remove (countdown->timer);
  g_free (countdown);
}

static void
set_response (AdwAlertDialog *dialog, const gchar *id, const gchar *label, gint seconds)
{
  g_autofree gchar *text = seconds > 0 ? g_strdup_printf ("%s (%d)", label, seconds) : NULL;
  adw_alert_dialog_set_response_label (dialog, id, text ? text : label);
  adw_alert_dialog_set_response_enabled (dialog, id, seconds <= 0);
}

static void
update_responses (AdwAlertDialog *dialog, gint remaining)
{
  const gchar *context = "NotificationDialog|";
  set_response (dialog, "suppress", g_dpgettext2 (GETTEXT_PACKAGE, context, "Don't show again"), remaining);
  set_response (dialog, "close", g_dpgettext2 (GETTEXT_PACKAGE, context, "Close"), remaining - 5);
  adw_dialog_set_can_close (ADW_DIALOG (dialog), remaining <= 5);
}

static gboolean
tick (gpointer data)
{
  g_autoptr (AdwAlertDialog) dialog = g_object_ref (data);
  NotificationCountdown *countdown = g_object_get_data (G_OBJECT (dialog), "mesh-notification-countdown");
  update_responses (dialog, --countdown->remaining);
  if (countdown->remaining <= 0)
    {
      countdown->timer = 0;
      return G_SOURCE_REMOVE;
    }
  return G_SOURCE_CONTINUE;
}

static void
answer (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (GTask) task = data;
  const gchar *response = adw_alert_dialog_choose_finish (ADW_ALERT_DIALOG (source), result);
  if (!g_task_return_error_if_cancelled (task))
    g_task_return_boolean (task, g_strcmp0 (response, "suppress") == 0);
}

void
mesh_notification_dialog_choose (GtkWidget *parent, MeshNotificationEntry *entry, GCancellable *cancel, GAsyncReadyCallback callback, gpointer data)
{
  g_autoptr (GTask) task = g_task_new (NULL, cancel, callback, data);
  if (g_task_return_error_if_cancelled (task))
    return;
  AdwAlertDialog *dialog = ADW_ALERT_DIALOG (adw_alert_dialog_new (
      C_ ("NotificationDialog|", "Notification"), mesh_notification_entry_message (entry)));
  const gchar *icon = mesh_notification_entry_severity (entry) == MESH_NOTIFICATION_CRITICAL  ? "dialog-error-symbolic"
                      : mesh_notification_entry_severity (entry) == MESH_NOTIFICATION_WARNING ? "dialog-warning-symbolic"
                                                                                              : "dialog-information-symbolic";
  GtkWidget *picture = gtk_image_new_from_icon_name (icon);
  gtk_image_set_pixel_size (GTK_IMAGE (picture), 32);
  adw_alert_dialog_set_extra_child (dialog, picture);
  adw_alert_dialog_add_responses (dialog, "suppress", "", "close", "", NULL);
  adw_alert_dialog_set_close_response (dialog, "close");
  adw_alert_dialog_set_default_response (dialog, "close");
  NotificationCountdown *countdown = g_new0 (NotificationCountdown, 1);
  countdown->remaining = 10;
  countdown->timer = g_timeout_add_seconds (1, tick, dialog);
  g_object_set_data_full (G_OBJECT (dialog), "mesh-notification-countdown", countdown, countdown_free);
  update_responses (dialog, countdown->remaining);
  adw_alert_dialog_choose (dialog, parent, cancel, answer, g_steal_pointer (&task));
}

gboolean
mesh_notification_dialog_finish (GAsyncResult *result, GError **error)
{
  return g_task_propagate_boolean (G_TASK (result), error);
}
