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
refresh (GtkButton *button, GtkWidget *widget)
{
  (void) button;
  mesh_version_select_widget_reload (widget);
}

static void
selection_changed (GtkSingleSelection *selection, GParamSpec *property, AdwAlertDialog *dialog)
{
  (void) property;
  adw_alert_dialog_set_response_enabled (dialog, "ok", gtk_single_selection_get_selected_item (selection) != NULL);
}

static void
accepted (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (GTask) task = data;
  AdwAlertDialog *dialog = ADW_ALERT_DIALOG (source);
  const gchar *response = adw_alert_dialog_choose_finish (dialog, result);
  if (g_task_return_error_if_cancelled (task))
    return;
  GtkWidget *selector = g_object_get_data (source, "mesh-version-dialog-selector");
  MeshBaseVersion *version = g_strcmp0 (response, "ok") == 0 ? mesh_version_select_widget_selected (selector) : NULL;
  g_task_return_pointer (task, version ? g_object_ref (version) : NULL, version ? g_object_unref : NULL);
}

void
mesh_version_select_dialog_choose (GtkWidget *parent, MeshVersionList *versions, MeshVersionProxy *proxy, const MeshVersionDialogOptions *options, GCancellable *cancel, GAsyncReadyCallback callback, gpointer data)
{
  g_autoptr (GTask) task = g_task_new (NULL, cancel, callback, data);
  if (g_task_return_error_if_cancelled (task))
    return;
  const gchar *context = "VersionSelectDialog|";
  const gchar *title = options && options->title ? options->title : g_dpgettext2 (GETTEXT_PACKAGE, context, "Choose Version");
  AdwAlertDialog *dialog = ADW_ALERT_DIALOG (adw_alert_dialog_new (title, NULL));
  gboolean required = options && options->require_selection;
  adw_dialog_set_content_width (ADW_DIALOG (dialog), 400);
  adw_dialog_set_can_close (ADW_DIALOG (dialog), !required);

  GtkWidget *box = gtk_box_new (GTK_ORIENTATION_VERTICAL, 8);
  GtkWidget *selector = mesh_version_select_widget_new (proxy);
  gtk_widget_set_size_request (selector, -1, 260);
  gtk_box_append (GTK_BOX (box), selector);
  GtkWidget *button = gtk_button_new_with_mnemonic (g_dpgettext2 (GETTEXT_PACKAGE, context, "&Refresh")[0] == '&'
                                                        ? "_Refresh"
                                                        : g_dpgettext2 (GETTEXT_PACKAGE, context, "&Refresh"));
  gtk_widget_set_halign (button, GTK_ALIGN_START);
  gtk_widget_set_tooltip_text (button, g_dpgettext2 (GETTEXT_PACKAGE, context, "Reloads the version list."));
  gtk_box_append (GTK_BOX (box), button);
  g_signal_connect_object (button, "clicked", G_CALLBACK (refresh), selector, 0);

  adw_alert_dialog_set_extra_child (dialog, box);
  adw_alert_dialog_add_responses (dialog, "cancel", _ ("Cancel"), "ok", _ ("OK"), NULL);
  adw_alert_dialog_set_default_response (dialog, "ok");
  adw_alert_dialog_set_close_response (dialog, "cancel");
  adw_alert_dialog_set_response_enabled (dialog, "cancel", !required);
  adw_alert_dialog_set_response_appearance (dialog, "ok", ADW_RESPONSE_SUGGESTED);
  adw_alert_dialog_set_response_enabled (dialog, "ok", FALSE);
  g_object_set_data (G_OBJECT (dialog), "mesh-version-dialog-selector", selector);

  GtkSingleSelection *selection = mesh_version_select_widget_selection (selector);
  g_signal_connect_object (selection, "notify::selected-item", G_CALLBACK (selection_changed), dialog, 0);
  if (options)
    {
      mesh_version_select_widget_set_current (selector, options->current);
      if (options->empty || options->empty_error)
        mesh_version_select_widget_set_empty_text (selector, options->empty, options->empty_error);
      if (options->expand_column >= 0)
        mesh_version_select_widget_expand_column (selector, (guint) options->expand_column);
    }
  mesh_version_select_widget_initialize (selector, versions);
  adw_alert_dialog_choose (dialog, parent, cancel, accepted, g_steal_pointer (&task));
}

MeshBaseVersion *
mesh_version_select_dialog_finish (GAsyncResult *result, GError **error)
{
  return g_task_propagate_pointer (G_TASK (result), error);
}
