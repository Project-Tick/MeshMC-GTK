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
  GtkListBox *accounts;
  GtkCheckButton *global;
  GtkCheckButton *instance;
} ProfileFields;

void
mesh_profile_selection_free (MeshProfileSelection *selection)
{
  if (selection)
    {
      g_clear_object (&selection->account);
      g_free (selection);
    }
}

static void
selected (GtkListBox *list, GtkListBoxRow *row, AdwAlertDialog *dialog)
{
  (void) list;
  adw_alert_dialog_set_response_enabled (dialog, "ok", row != NULL);
}

static void
activated (GtkListBox *list, GtkListBoxRow *row, AdwAlertDialog *dialog)
{
  gtk_list_box_select_row (list, row);
  GtkWidget *accept = adw_dialog_get_default_widget (ADW_DIALOG (dialog));
  if (accept)
    gtk_widget_activate (accept);
}

static void
answer (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (GTask) task = data;
  const gchar *response = adw_alert_dialog_choose_finish (ADW_ALERT_DIALOG (source), result);
  if (g_task_return_error_if_cancelled (task))
    return;
  MeshProfileSelection *selection = NULL;
  if (g_strcmp0 (response, "ok") == 0)
    {
      ProfileFields *fields = g_object_get_data (source, "mesh-profile-fields");
      GtkListBoxRow *row = gtk_list_box_get_selected_row (fields->accounts);
      MeshMinecraftAccount *account = row ? g_object_get_data (G_OBJECT (row), "mesh-account") : NULL;
      if (account)
        {
          selection = g_new0 (MeshProfileSelection, 1);
          selection->account = g_object_ref (account);
          selection->as_global_default = gtk_widget_get_visible (GTK_WIDGET (fields->global)) && gtk_check_button_get_active (fields->global);
          selection->as_instance_default = gtk_widget_get_visible (GTK_WIDGET (fields->instance)) && gtk_check_button_get_active (fields->instance);
        }
    }
  g_task_return_pointer (task, selection, (GDestroyNotify) mesh_profile_selection_free);
}

void
mesh_profile_select_dialog_choose (GtkWidget *parent, MeshAccountList *accounts, const gchar *message, gboolean global_option, gboolean instance_option, GCancellable *cancel, GAsyncReadyCallback callback, gpointer data)
{
  g_autoptr (GTask) task = g_task_new (NULL, cancel, callback, data);
  if (g_task_return_error_if_cancelled (task))
    return;
  const gchar *context = "ProfileSelectDialog|";
  AdwAlertDialog *dialog = ADW_ALERT_DIALOG (adw_alert_dialog_new (g_dpgettext2 (GETTEXT_PACKAGE, context, "Select an Account"), message));
  ProfileFields *fields = g_new0 (ProfileFields, 1);
  GtkWidget *box = gtk_box_new (GTK_ORIENTATION_VERTICAL, 8);
  GtkWidget *scroll = gtk_scrolled_window_new ();
  gtk_scrolled_window_set_policy (GTK_SCROLLED_WINDOW (scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
  gtk_scrolled_window_set_max_content_height (GTK_SCROLLED_WINDOW (scroll), 240);
  gtk_scrolled_window_set_propagate_natural_height (GTK_SCROLLED_WINDOW (scroll), TRUE);
  fields->accounts = GTK_LIST_BOX (gtk_list_box_new ());
  gtk_list_box_set_activate_on_single_click (fields->accounts, FALSE);
  gtk_widget_add_css_class (GTK_WIDGET (fields->accounts), "boxed-list");
  gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (scroll), GTK_WIDGET (fields->accounts));
  gtk_box_append (GTK_BOX (box), scroll);

  GListModel *model = mesh_account_list_model (accounts);
  const guint count = g_list_model_get_n_items (model);
  for (guint i = 0; i < count; ++i)
    {
      g_autoptr (MeshMinecraftAccount) account = g_list_model_get_item (model, i);
      const gchar *name = mesh_minecraft_account_profile_name (account);
      g_autofree gchar *in_use = mesh_minecraft_account_is_in_use (account) ? mesh_format (g_dpgettext2 (GETTEXT_PACKAGE, context, "%1 (in use)"), (const gchar *const[]){ name, NULL }) : NULL;
      g_autoptr (GdkPixbuf) face = mesh_minecraft_account_face (account);
      g_autoptr (GdkTexture) texture = NULL;
      if (face)
        {
          g_autoptr (GBytes) pixels = gdk_pixbuf_read_pixel_bytes (face);
          GdkMemoryFormat format = gdk_pixbuf_get_has_alpha (face) ? GDK_MEMORY_R8G8B8A8 : GDK_MEMORY_R8G8B8;
          texture = gdk_memory_texture_new (gdk_pixbuf_get_width (face), gdk_pixbuf_get_height (face), format,
                                            pixels, (gsize) gdk_pixbuf_get_rowstride (face));
        }
      GtkWidget *image = gtk_image_new_from_paintable (GDK_PAINTABLE (texture));
      GtkWidget *row = gtk_list_box_row_new ();
      GtkWidget *label = gtk_label_new (in_use ? in_use : name);
      GtkWidget *content = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 8);
      gtk_box_append (GTK_BOX (content), image);
      gtk_box_append (GTK_BOX (content), label);
      gtk_list_box_row_set_child (GTK_LIST_BOX_ROW (row), content);
      g_object_set_data_full (G_OBJECT (row), "mesh-account", g_steal_pointer (&account), g_object_unref);
      gtk_list_box_append (fields->accounts, row);
    }
  fields->global = GTK_CHECK_BUTTON (gtk_check_button_new_with_label (g_dpgettext2 (GETTEXT_PACKAGE, context, "Use as default?")));
  fields->instance = GTK_CHECK_BUTTON (gtk_check_button_new_with_label (g_dpgettext2 (GETTEXT_PACKAGE, context, "Use as default for this instance only?")));
  gtk_widget_set_visible (GTK_WIDGET (fields->global), global_option);
  gtk_widget_set_visible (GTK_WIDGET (fields->instance), instance_option);
  gtk_box_append (GTK_BOX (box), GTK_WIDGET (fields->global));
  gtk_box_append (GTK_BOX (box), GTK_WIDGET (fields->instance));
  adw_alert_dialog_set_extra_child (dialog, box);

  g_object_set_data_full (G_OBJECT (dialog), "mesh-profile-fields", fields, g_free);
  adw_alert_dialog_add_responses (dialog, "cancel", _ ("Cancel"), "ok", _ ("OK"), NULL);
  adw_alert_dialog_set_default_response (dialog, "ok");
  adw_alert_dialog_set_close_response (dialog, "cancel");
  adw_alert_dialog_set_response_enabled (dialog, "ok", count != 0);
  adw_alert_dialog_set_response_appearance (dialog, "ok", ADW_RESPONSE_SUGGESTED);
  g_signal_connect_object (fields->accounts, "row-selected", G_CALLBACK (selected), dialog, 0);
  g_signal_connect_object (fields->accounts, "row-activated", G_CALLBACK (activated), dialog, 0);
  gtk_list_box_select_row (fields->accounts, gtk_list_box_get_row_at_index (fields->accounts, 0));
  adw_alert_dialog_choose (dialog, parent, cancel, answer, g_steal_pointer (&task));
}

MeshProfileSelection *
mesh_profile_select_dialog_finish (GAsyncResult *result, GError **error)
{
  return g_task_propagate_pointer (G_TASK (result), error);
}
