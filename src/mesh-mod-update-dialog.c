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
  GtkCheckButton *check;
  MeshDownloadItem *item;
} UpdateRow;

static void
row_free (gpointer data)
{
  UpdateRow *row = data;
  mesh_download_item_free (row->item);
  g_free (row);
}

static void
choose_rows (GtkButton *button, AdwAlertDialog *dialog)
{
  GPtrArray *rows = g_object_get_data (G_OBJECT (dialog), "mesh-update-rows");
  gboolean select = GPOINTER_TO_INT (g_object_get_data (G_OBJECT (button), "mesh-select-all"));
  for (guint i = 0; i < rows->len; ++i)
    gtk_check_button_set_active (((UpdateRow *) rows->pdata[i])->check, select);
}

static void
answer (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (GTask) task = data;
  const gchar *response = adw_alert_dialog_choose_finish (ADW_ALERT_DIALOG (source), result);
  if (g_task_return_error_if_cancelled (task))
    return;
  GPtrArray *plan = NULL;
  if (g_strcmp0 (response, "update") == 0)
    {
      plan = g_ptr_array_new_with_free_func ((GDestroyNotify) mesh_download_item_free);
      GPtrArray *rows = g_object_get_data (source, "mesh-update-rows");
      for (guint i = 0; i < rows->len; ++i)
        {
          UpdateRow *row = rows->pdata[i];
          if (gtk_check_button_get_active (row->check))
            g_ptr_array_add (plan, mesh_download_item_copy (row->item));
        }
    }
  g_task_return_pointer (task, plan, (GDestroyNotify) g_ptr_array_unref);
}

static void
grid_text (GtkGrid *grid, gint column, gint row, const gchar *text)
{
  GtkWidget *label = gtk_label_new (text);
  gtk_label_set_xalign (GTK_LABEL (label), 0.0f);
  gtk_label_set_wrap (GTK_LABEL (label), TRUE);
  if (row == 0)
    gtk_widget_add_css_class (label, "heading");
  gtk_grid_attach (grid, label, column, row, 1, 1);
}

void
mesh_mod_update_dialog_choose (GtkWidget *parent, const GPtrArray *updates, MeshModMetadataIndex *installed, GCancellable *cancel, GAsyncReadyCallback callback, gpointer data)
{
  g_autoptr (GTask) task = g_task_new (NULL, cancel, callback, data);
  if (g_task_return_error_if_cancelled (task))
    return;
  guint length = updates ? updates->len : 0;
  g_autofree gchar *count = g_strdup_printf ("%u", length);
  g_autofree gchar *summary = length ? mesh_format (C_ ("ModUpdateDialog|", "%1 mod(s) have newer compatible versions. Tick the ones you want to update."), (const gchar *const[]){ count, NULL })
                                     : NULL;
  AdwAlertDialog *dialog = ADW_ALERT_DIALOG (adw_alert_dialog_new (C_ ("ModUpdateDialog|", "Available Mod Updates"),
                                                                   summary ? summary : C_ ("ModUpdateDialog|", "All mods are up to date.")));
  adw_dialog_set_content_width (ADW_DIALOG (dialog), 620);
  GPtrArray *rows = g_ptr_array_new_with_free_func (row_free);
  g_object_set_data_full (G_OBJECT (dialog), "mesh-update-rows", rows, (GDestroyNotify) g_ptr_array_unref);

  GtkWidget *box = gtk_box_new (GTK_ORIENTATION_VERTICAL, 8);
  GtkWidget *scroll = gtk_scrolled_window_new ();
  gtk_scrolled_window_set_max_content_height (GTK_SCROLLED_WINDOW (scroll), 250);
  gtk_scrolled_window_set_propagate_natural_height (GTK_SCROLLED_WINDOW (scroll), TRUE);
  gtk_scrolled_window_set_policy (GTK_SCROLLED_WINDOW (scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
  GtkGrid *grid = GTK_GRID (gtk_grid_new ());
  gtk_widget_set_valign (GTK_WIDGET (grid), GTK_ALIGN_START);
  gtk_grid_set_column_spacing (grid, 12);
  gtk_grid_set_row_spacing (grid, 6);
  grid_text (grid, 0, 0, C_ ("ModUpdateDialog|", "Mod"));
  grid_text (grid, 1, 0, C_ ("ModUpdateDialog|", "Source"));
  grid_text (grid, 2, 0, C_ ("ModUpdateDialog|", "Current"));
  grid_text (grid, 3, 0, C_ ("ModUpdateDialog|", "New"));
  for (guint i = 0; i < length; ++i)
    {
      const MeshDownloadItem *item = updates->pdata[i];
      const MeshModOrigin *origin = item->origin;
      g_autoptr (MeshModOrigin) old = installed && item->replaces_filename
                                          ? mesh_mod_metadata_index_get (installed, item->replaces_filename)
                                          : NULL;
      UpdateRow *row = g_new0 (UpdateRow, 1);
      row->item = mesh_download_item_copy (item);
      row->check = GTK_CHECK_BUTTON (gtk_check_button_new_with_label (origin->name ? origin->name : origin->filename));
      gtk_check_button_set_active (row->check, TRUE);
      gtk_widget_set_hexpand (GTK_WIDGET (row->check), TRUE);
      const gchar *current = old && old->version_id ? old->version_id : "";
      const gchar *next = origin->version_id ? origin->version_id : "";
      const gchar *args[] = { current, next, item->replaces_filename ? item->replaces_filename : "", origin->filename, NULL };
      g_autofree gchar *tooltip = mesh_format (C_ ("ModUpdateDialog|", "%1 → %2\nFile: %3 → %4"), args);
      gtk_widget_set_tooltip_text (GTK_WIDGET (row->check), tooltip);
      gtk_grid_attach (grid, GTK_WIDGET (row->check), 0, i + 1, 1, 1);
      grid_text (grid, 1, i + 1, origin->platform);
      grid_text (grid, 2, i + 1, current);
      grid_text (grid, 3, i + 1, next);
      g_ptr_array_add (rows, row);
    }
  gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (scroll), GTK_WIDGET (grid));
  gtk_box_append (GTK_BOX (box), scroll);
  GtkWidget *buttons = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 6);
  GtkWidget *all = gtk_button_new_with_label (C_ ("ModUpdateDialog|", "Select all"));
  GtkWidget *none = gtk_button_new_with_label (C_ ("ModUpdateDialog|", "Select none"));
  g_object_set_data (G_OBJECT (all), "mesh-select-all", GINT_TO_POINTER (TRUE));
  gtk_box_append (GTK_BOX (buttons), all);
  gtk_box_append (GTK_BOX (buttons), none);
  gtk_box_append (GTK_BOX (box), buttons);
  g_signal_connect_object (all, "clicked", G_CALLBACK (choose_rows), dialog, 0);
  g_signal_connect_object (none, "clicked", G_CALLBACK (choose_rows), dialog, 0);

  adw_alert_dialog_set_extra_child (dialog, box);
  adw_alert_dialog_add_responses (dialog, "cancel", _ ("Cancel"), "update", C_ ("ModUpdateDialog|", "Update"), NULL);
  adw_alert_dialog_set_close_response (dialog, "cancel");
  adw_alert_dialog_set_response_enabled (dialog, "update", length > 0);
  adw_alert_dialog_set_response_appearance (dialog, "update", ADW_RESPONSE_SUGGESTED);
  adw_alert_dialog_choose (dialog, parent, cancel, answer, g_steal_pointer (&task));
}

GPtrArray *
mesh_mod_update_dialog_finish (GAsyncResult *result, GError **error)
{
  return g_task_propagate_pointer (G_TASK (result), error);
}
