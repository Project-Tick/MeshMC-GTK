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

#include "mesh-desktop-services.h"
#include "mesh-dialogs.h"
#include "mesh-flame-api.h"

typedef struct
{
  gchar *filename;
  gchar *url;
  GtkLabel *status;
  GtkWidget *download;
} BlockedRow;

typedef struct
{
  GPtrArray *rows;
  GFile *downloads;
  GFileMonitor *watch;
} BlockedDialog;

static void
free_row (gpointer data)
{
  BlockedRow *row = data;
  g_free (row->filename);
  g_free (row->url);
  g_free (row);
}

static void
free_dialog (gpointer data)
{
  BlockedDialog *view = data;
  if (view->watch)
    g_file_monitor_cancel (view->watch);
  g_clear_object (&view->watch);
  g_clear_object (&view->downloads);
  g_ptr_array_unref (view->rows);
  g_free (view);
}

static GFile *
found_file (BlockedDialog *view, BlockedRow *row)
{
  if (!view->downloads || !row->filename || !*row->filename || strchr (row->filename, '/') || strchr (row->filename, '\\'))
    return NULL;
  GFile *file = g_file_get_child (view->downloads, row->filename);
  if (g_file_query_file_type (file, G_FILE_QUERY_INFO_NONE, NULL) == G_FILE_TYPE_REGULAR)
    return file;
  g_object_unref (file);
  return NULL;
}

static void
scan (AdwAlertDialog *dialog)
{
  BlockedDialog *view = g_object_get_data (G_OBJECT (dialog), "mesh-blocked-dialog");
  gboolean all_found = TRUE;
  for (guint i = 0; i < view->rows->len; ++i)
    {
      BlockedRow *row = view->rows->pdata[i];
      g_autoptr (GFile) file = found_file (view, row);
      g_autofree gchar *status = file ? g_strconcat ("✓ ", C_ ("BlockedModsDialog|", "Found"), NULL) : NULL;
      gtk_label_set_text (row->status, status ? status : C_ ("BlockedModsDialog|", "Missing"));
      gtk_widget_set_sensitive (row->download, !file);
      if (file)
        {
          gtk_widget_remove_css_class (GTK_WIDGET (row->status), "error");
          gtk_widget_add_css_class (GTK_WIDGET (row->status), "success");
        }
      else
        {
          gtk_widget_remove_css_class (GTK_WIDGET (row->status), "success");
          gtk_widget_add_css_class (GTK_WIDGET (row->status), "error");
          all_found = FALSE;
        }
    }
  adw_alert_dialog_set_response_enabled (dialog, "continue", all_found);
}

static void
downloads_changed (GFileMonitor *monitor, GFile *file, GFile *other, GFileMonitorEvent event, AdwAlertDialog *dialog)
{
  (void) monitor;
  (void) file;
  (void) other;
  (void) event;
  scan (dialog);
}

static void
open_download (GtkButton *button, gpointer data)
{
  BlockedRow *row = data;
  g_autoptr (GError) error = NULL;
  if (!mesh_desktop_open_uri (row->url, &error))
    mesh_custom_message_box_show (GTK_WIDGET (button), _ ("Error"), error->message);
}

static void
answer (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (GTask) task = data;
  const gchar *response = adw_alert_dialog_choose_finish (ADW_ALERT_DIALOG (source), result);
  if (g_task_return_error_if_cancelled (task))
    return;
  if (g_strcmp0 (response, "continue") != 0)
    {
      g_task_return_pointer (task, NULL, NULL);
      return;
    }
  BlockedDialog *view = g_object_get_data (source, "mesh-blocked-dialog");
  GPtrArray *files = g_ptr_array_new_with_free_func (g_object_unref);
  for (guint i = 0; i < view->rows->len; ++i)
    {
      GFile *file = found_file (view, view->rows->pdata[i]);
      if (!file)
        {
          g_ptr_array_unref (files);
          g_task_return_new_error (task, G_IO_ERROR, G_IO_ERROR_NOT_FOUND, "%s", C_ ("BlockedModsDialog|", "Missing"));
          return;
        }
      g_ptr_array_add (files, file);
    }
  g_task_return_pointer (task, files, (GDestroyNotify) g_ptr_array_unref);
}

static GtkLabel *
grid_label (GtkGrid *grid, gint column, gint row, const gchar *text, gboolean markup)
{
  GtkWidget *widget = gtk_label_new (NULL);
  GtkLabel *label = GTK_LABEL (widget);
  if (markup)
    gtk_label_set_markup (label, text);
  else
    gtk_label_set_text (label, text);
  gtk_label_set_xalign (label, 0.0f);
  gtk_label_set_wrap (label, TRUE);
  gtk_widget_set_hexpand (widget, column == 0);
  gtk_grid_attach (grid, widget, column, row, 1, 1);
  return label;
}

void
mesh_blocked_mods_dialog_choose (GtkWidget *parent, const gchar *title, const gchar *description, const MeshBlockedMod *mods, gsize count, const gchar *directory, GCancellable *cancel, GAsyncReadyCallback callback, gpointer data)
{
  g_autoptr (GTask) task = g_task_new (NULL, cancel, callback, data);
  if (g_task_return_error_if_cancelled (task))
    return;
  AdwAlertDialog *dialog = ADW_ALERT_DIALOG (adw_alert_dialog_new (title, description));
  adw_dialog_set_content_width (ADW_DIALOG (dialog), 620);
  GtkWidget *scroller = gtk_scrolled_window_new ();
  gtk_scrolled_window_set_max_content_height (GTK_SCROLLED_WINDOW (scroller), 220);
  gtk_scrolled_window_set_propagate_natural_height (GTK_SCROLLED_WINDOW (scroller), TRUE);
  gtk_scrolled_window_set_policy (GTK_SCROLLED_WINDOW (scroller), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
  GtkGrid *grid = GTK_GRID (gtk_grid_new ());
  gtk_widget_set_valign (GTK_WIDGET (grid), GTK_ALIGN_START);
  gtk_grid_set_row_spacing (grid, 6);
  gtk_grid_set_column_spacing (grid, 12);
  grid_label (grid, 0, 0, C_ ("BlockedModsDialog|", "<b>Mod</b>"), TRUE);
  grid_label (grid, 1, 0, C_ ("BlockedModsDialog|", "<b>Status</b>"), TRUE);

  BlockedDialog *view = g_new0 (BlockedDialog, 1);
  view->rows = g_ptr_array_new_with_free_func (free_row);
  for (gsize i = 0; i < count; ++i)
    {
      const MeshBlockedMod *mod = &mods[i];
      BlockedRow *row = g_new0 (BlockedRow, 1);
      row->filename = g_strdup (mod->filename);
      row->url = mesh_curseforge_browser_download_uri (mod->project_id, mod->file_id);
      GtkLabel *label = grid_label (grid, 0, i + 1, mod->filename, FALSE);
      gtk_label_set_selectable (label, TRUE);
      row->status = grid_label (grid, 1, i + 1, C_ ("BlockedModsDialog|", "Missing"), FALSE);
      row->download = gtk_button_new_with_label (C_ ("BlockedModsDialog|", "Download"));
      gtk_grid_attach (grid, row->download, 2, i + 1, 1, 1);
      g_signal_connect (row->download, "clicked", G_CALLBACK (open_download), row);
      g_ptr_array_add (view->rows, row);
    }

  gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (scroller), GTK_WIDGET (grid));
  adw_alert_dialog_set_extra_child (dialog, scroller);
  adw_alert_dialog_add_responses (dialog, "cancel", _ ("Cancel"), "continue", C_ ("BlockedModsDialog|", "Continue"), NULL);
  adw_alert_dialog_set_close_response (dialog, "cancel");
  adw_alert_dialog_set_default_response (dialog, "continue");
  adw_alert_dialog_set_response_appearance (dialog, "continue", ADW_RESPONSE_SUGGESTED);
  if (!directory)
    directory = g_get_user_special_dir (G_USER_DIRECTORY_DOWNLOAD);
  if (directory)
    {
      view->downloads = g_file_new_for_path (directory);
      view->watch = g_file_monitor_directory (view->downloads, G_FILE_MONITOR_WATCH_MOVES, NULL, NULL);
      if (view->watch)
        g_signal_connect_object (view->watch, "changed", G_CALLBACK (downloads_changed), dialog, 0);
    }
  g_object_set_data_full (G_OBJECT (dialog), "mesh-blocked-dialog", view, free_dialog);
  scan (dialog);
  adw_alert_dialog_choose (dialog, parent, cancel, answer, g_steal_pointer (&task));
}

GPtrArray *
mesh_blocked_mods_dialog_finish (GAsyncResult *result, GError **error)
{
  return g_task_propagate_pointer (G_TASK (result), error);
}
