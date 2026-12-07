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

#include "mesh-gzip.h"
#include "mesh-log-pages.h"
#include "mesh-recursive-file-system-watcher.h"
#include "mesh-settings-page.h"

#define LOG_FILE_LIMIT (12 * 1024 * 1024)
#define LOG_TEXT_LIMIT 50000000

typedef struct
{
  MeshLogSearch search;
  MeshFileWatcher *watcher;
  MeshLogModel *model;
#ifdef MESH_MINECRAFT_HTTP
  SoupSession *session;
#endif
  GtkDropDown *files;
  GtkWidget *reload, *copy, *remove, *clean, *upload;
  gchar *directory, *selected, *text;
  GCancellable *load;
  gboolean updating;
} OtherLogs;

typedef struct
{
  gchar *path;
  gboolean unreadable;
} ReadLog;

typedef struct
{
  GtkWidget *page;
  GStrv files;
  gboolean all;
} DeleteLogs;

static OtherLogs *
view_for (GtkWidget *page)
{
  return g_object_get_data (G_OBJECT (page), "mesh-other-logs");
}

static void
cancel_load (OtherLogs *view)
{
  if (view->load)
    g_cancellable_cancel (view->load);
  g_clear_object (&view->load);
}

static void
free_view (gpointer data)
{
  OtherLogs *view = data;
  cancel_load (view);
  g_object_unref (view->watcher);
  g_object_unref (view->model);
#ifdef MESH_MINECRAFT_HTTP
  g_clear_object (&view->session);
#endif
  g_free (view->directory);
  g_free (view->selected);
  g_free (view->text);
  g_free (view);
}

static void
show_text (OtherLogs *view, gchar *text)
{
  g_free (view->text);
  view->text = text;
  mesh_log_model_clear (view->model);
  if (text && *text)
    {
      mesh_log_model_append (view->model, MESH_LOG_MESSAGE, text);
      GtkAdjustment *adjustment = gtk_scrolled_window_get_vadjustment (GTK_SCROLLED_WINDOW (view->search.view));
      gtk_adjustment_set_value (adjustment, gtk_adjustment_get_lower (adjustment));
    }
  gtk_widget_set_sensitive (view->copy, text != NULL);
#ifdef MESH_MINECRAFT_HTTP
  gtk_widget_set_sensitive (view->upload, text && view->session);
#endif
}

static void
read_log_free (gpointer data)
{
  ReadLog *log = data;
  g_free (log->path);
  g_free (log);
}

static void
read_log (GTask *task, gpointer source, gpointer data, GCancellable *cancel)
{
  (void) source;
  ReadLog *log = data;
  g_autoptr (GFile) file = g_file_new_for_path (log->path);
  g_autoptr (GError) error = NULL;
  g_autoptr (GBytes) bytes = mesh_fs_read_limited (file, LOG_FILE_LIMIT, cancel, &error);
  if (bytes && g_str_has_suffix (log->path, ".gz"))
    {
      GBytes *unpacked = mesh_gzip_decompress_limited (bytes, LOG_TEXT_LIMIT, &error);
      g_bytes_unref (bytes);
      bytes = unpacked;
      log->unreadable = !bytes;
    }
  if (!bytes)
    {
      g_task_return_error (task, g_steal_pointer (&error));
      return;
    }
  gsize size;
  const gchar *raw = g_bytes_get_data (bytes, &size);
  gchar *text = raw ? g_utf8_make_valid (raw, size) : g_strdup ("");
  g_task_return_pointer (task, text, g_free);
}

static void
read_done (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) data;
  GtkWidget *page = GTK_WIDGET (source);
  OtherLogs *view = view_for (page);
  GTask *task = G_TASK (result);
  if (view->load != g_task_get_cancellable (task))
    return;
  g_clear_object (&view->load);
  g_autoptr (GError) error = NULL;
  gchar *text = g_task_propagate_pointer (task, &error);
  ReadLog *log = g_task_get_task_data (task);
  if (text)
    show_text (view, text);
  else if (g_error_matches (error, G_IO_ERROR, G_IO_ERROR_MESSAGE_TOO_LARGE) || g_error_matches (error, G_IO_ERROR, G_IO_ERROR_NO_SPACE))
    show_text (view, mesh_format (C_ ("OtherLogsPage|", "The file (%1) is too big. You may want to open it in a viewer optimized for large files."), (const gchar *[]){ log->path, NULL }));
  else if (log->unreadable)
    show_text (view, mesh_format (C_ ("OtherLogsPage|", "The file (%1) is not readable."), (const gchar *[]){ log->path, NULL }));
  else if (!g_error_matches (error, G_IO_ERROR, G_IO_ERROR_CANCELLED) && gtk_widget_get_root (page))
    {
      g_autofree gchar *message = mesh_format (C_ ("OtherLogsPage|", "Unable to open %1 for reading: %2"), (const gchar *[]){ view->selected, error->message, NULL });
      mesh_custom_message_box_show (page, C_ ("OtherLogsPage|", "Error"), message);
    }
}

static void
reload_log (GtkButton *button, GtkWidget *page)
{
  (void) button;
  OtherLogs *view = view_for (page);
  cancel_load (view);
  show_text (view, NULL);
  if (!view->selected)
    return;
  ReadLog *log = g_new0 (ReadLog, 1);
  log->path = mesh_fs_path_inside (view->directory, view->selected);
  if (!log->path)
    {
      read_log_free (log);
      return;
    }
  view->load = g_cancellable_new ();
  g_autoptr (GTask) task = g_task_new (page, view->load, read_done, NULL);
  g_task_set_task_data (task, log, read_log_free);
  g_task_run_in_thread (task, read_log);
}

static void
file_selected (GtkDropDown *files, GParamSpec *property, GtkWidget *page)
{
  (void) property;
  OtherLogs *view = view_for (page);
  if (view->updating)
    return;
  GtkStringObject *item = gtk_drop_down_get_selected_item (files);
  g_set_str (&view->selected, item ? gtk_string_object_get_string (item) : NULL);
  gtk_widget_set_sensitive (view->remove, view->selected != NULL);
  gtk_widget_set_sensitive (view->reload, view->selected != NULL);
  reload_log (NULL, page);
}

static void
files_changed (MeshFileWatcher *watcher, GtkWidget *page)
{
  OtherLogs *view = view_for (page);
  GPtrArray *paths = mesh_file_watcher_get_files (watcher);
  g_autoptr (GtkStringList) names = gtk_string_list_new (NULL);
  guint selected = GTK_INVALID_LIST_POSITION;
  for (guint i = 0; i < paths->len; ++i)
    {
      const gchar *path = paths->pdata[i];
      gtk_string_list_append (names, path);
      if (g_strcmp0 (view->selected, path) == 0)
        selected = i;
    }
  view->updating = TRUE;
  gtk_drop_down_set_model (view->files, G_LIST_MODEL (names));
  gtk_drop_down_set_selected (view->files, selected);
  view->updating = FALSE;
  if (selected == GTK_INVALID_LIST_POSITION)
    file_selected (view->files, NULL, page);
  gtk_widget_set_sensitive (view->clean, paths->len > 0);
}

static void
opened (GtkWidget *page)
{
  OtherLogs *view = view_for (page);
  mesh_file_watcher_set_enabled (view->watcher, TRUE);
  files_changed (view->watcher, page);
}

static void
closed (GtkWidget *page)
{
  mesh_file_watcher_set_enabled (view_for (page)->watcher, FALSE);
}

static void
copy_log (GtkButton *button, GtkWidget *page)
{
  (void) button;
  mesh_gui_copy_text (page, view_for (page)->text);
}

#ifdef MESH_MINECRAFT_HTTP
static void
upload_confirmed (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (GtkWidget) page = data;
  OtherLogs *view = view_for (page);
  const gchar *response = adw_alert_dialog_choose_finish (ADW_ALERT_DIALOG (source), result);
  if (g_strcmp0 (response, "upload") == 0 && view->text && gtk_widget_get_root (page))
    mesh_gui_upload_paste_async (page, view->session, page_settings (page), view->text, NULL, NULL, NULL);
}

static void
upload_log (GtkButton *button, GtkWidget *page)
{
  (void) button;
  AdwAlertDialog *dialog = log_upload_confirmation (C_ ("OtherLogsPage|", "Log upload"), C_ ("OtherLogsPage|", "Are you sure you want to upload this log file?"));
  adw_alert_dialog_choose (dialog, page, NULL, upload_confirmed, g_object_ref (page));
}
#endif

static void
delete_answered (GObject *source, GAsyncResult *result, gpointer data)
{
  DeleteLogs *request = data;
  GtkWidget *page = request->page;
  OtherLogs *view = view_for (page);
  const gchar *response = adw_alert_dialog_choose_finish (ADW_ALERT_DIALOG (source), result);
  if (g_strcmp0 (response, "delete") == 0)
    {
      g_autoptr (GString) failed = g_string_new (NULL);
      for (guint i = 0; request->files[i]; ++i)
        {
          g_autofree gchar *path = mesh_fs_path_inside (view->directory, request->files[i]);
          if (!path)
            continue;
          g_autoptr (GFile) file = g_file_new_for_path (path);
          g_autoptr (GError) error = NULL;
          if (!g_file_delete (file, NULL, &error))
            {
              if (request->all)
                g_string_append_printf (failed, "%s\n", request->files[i]);
              else
                {
                  g_autofree gchar *message = mesh_format (C_ ("OtherLogsPage|", "Unable to delete %1: %2"), (const gchar *[]){ request->files[i], error->message, NULL });
                  mesh_custom_message_box_show (page, C_ ("OtherLogsPage|", "Error"), message);
                }
            }
        }
      if (failed->len)
        {
          g_autofree gchar *message = mesh_format (C_ ("OtherLogsPage|", "Couldn't delete some files:\n%1"), (const gchar *[]){ failed->str, NULL });
          mesh_custom_message_box_show (page, C_ ("OtherLogsPage|", "Error"), message);
        }
    }
  g_strfreev (request->files);
  g_object_unref (page);
  g_free (request);
}

static void
delete_files (GtkWidget *page, GStrv files, gboolean all)
{
  DeleteLogs *request = g_new0 (DeleteLogs, 1);
  request->page = g_object_ref (page);
  request->files = files;
  request->all = all;
  guint count = g_strv_length (files);
  g_autofree gchar *names = all ? g_strjoinv ("\n", files) : g_strdup (files[0]);
  g_autofree gchar *question = mesh_format (all ? C_ ("OtherLogsPage|", "Do you really want to delete these files?\n%1") : C_ ("OtherLogsPage|", "Do you really want to delete %1?"), (const gchar *[]){ names, NULL });
  AdwAlertDialog *dialog = ADW_ALERT_DIALOG (adw_alert_dialog_new ((all ? C_ ("OtherLogsPage|", "Clean up") : C_ ("OtherLogsPage|", "Delete")),
                                                                   all && count > 5 ? C_ ("OtherLogsPage|", "Do you really want to delete all log files?") : question));
  if (all && count > 5)
    {
      GtkWidget *list = gtk_label_new (names);
      gtk_label_set_xalign (GTK_LABEL (list), 0);
      gtk_label_set_selectable (GTK_LABEL (list), TRUE);
      GtkWidget *scroll = gtk_scrolled_window_new ();
      gtk_scrolled_window_set_max_content_height (GTK_SCROLLED_WINDOW (scroll), 140);
      gtk_scrolled_window_set_propagate_natural_height (GTK_SCROLLED_WINDOW (scroll), TRUE);
      gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (scroll), list);
      adw_alert_dialog_set_extra_child (dialog, scroll);
    }
  adw_alert_dialog_add_responses (dialog, "cancel", all ? _ ("Cancel") : _ ("No"), "delete", all ? _ ("OK") : _ ("Yes"), NULL);
  adw_alert_dialog_set_close_response (dialog, "cancel");
  adw_alert_dialog_set_default_response (dialog, "cancel");
  adw_alert_dialog_set_response_appearance (dialog, "delete", ADW_RESPONSE_DESTRUCTIVE);
  adw_alert_dialog_choose (dialog, page, NULL, delete_answered, request);
}

static void
delete_log (GtkButton *button, GtkWidget *page)
{
  (void) button;
  OtherLogs *view = view_for (page);
  if (view->selected)
    {
      GStrv names = g_new0 (gchar *, 2);
      names[0] = g_strdup (view->selected);
      delete_files (page, names, FALSE);
    }
}

static void
clean_logs (GtkButton *button, GtkWidget *page)
{
  (void) button;
  GPtrArray *files = mesh_file_watcher_get_files (view_for (page)->watcher);
  if (files->len)
    {
      GStrv names = g_new0 (gchar *, files->len + 1);
      for (guint i = 0; i < files->len; ++i)
        names[i] = g_strdup (files->pdata[i]);
      delete_files (page, names, TRUE);
    }
}

MeshPageSpec
mesh_other_logs_page_new (const gchar *directory, MeshPathFilter filter, gpointer data, GDestroyNotify destroy, MeshSettings *settings, SoupSession *session)
{
  GtkWidget *page = gtk_box_new (GTK_ORIENTATION_VERTICAL, 6);
  OtherLogs *view = g_new0 (OtherLogs, 1);
  view->directory = g_canonicalize_filename (directory, NULL);
  view->watcher = mesh_file_watcher_new ();
  view->model = mesh_log_model_new ();
#ifdef MESH_MINECRAFT_HTTP
  view->session = session ? g_object_ref (session) : NULL;
#else
  (void) session;
#endif
  page_set_settings (page, settings);
  g_object_set_data_full (G_OBJECT (page), "mesh-other-logs", view, free_view);
  view->files = GTK_DROP_DOWN (gtk_drop_down_new (NULL, NULL));
  gtk_widget_set_hexpand (GTK_WIDGET (view->files), TRUE);
  gtk_accessible_update_property (GTK_ACCESSIBLE (view->files), GTK_ACCESSIBLE_PROPERTY_LABEL, C_ ("OtherLogsPage|", "Other logs"), -1);
  gtk_box_append (GTK_BOX (page), GTK_WIDGET (view->files));

  view->search.view = mesh_log_view_new ();
  mesh_log_view_set_model (view->search.view, view->model);
  mesh_log_view_bind_font (view->search.view, settings);
  gtk_widget_set_vexpand (view->search.view, TRUE);
  gtk_box_append (GTK_BOX (page), view->search.view);
  AdwWrapBox *actions = ADW_WRAP_BOX (adw_wrap_box_new ());
  adw_wrap_box_set_child_spacing (actions, 6);
  adw_wrap_box_set_line_spacing (actions, 6);
  view->copy = log_button (C_ ("OtherLogsPage|", "Copy"), G_CALLBACK (copy_log), page);
  view->remove = log_button (C_ ("OtherLogsPage|", "Delete"), G_CALLBACK (delete_log), page);
  adw_wrap_box_append (actions, view->copy);
  adw_wrap_box_append (actions, view->remove);
#ifdef MESH_MINECRAFT_HTTP
  view->upload = log_button (C_ ("OtherLogsPage|", "Upload"), G_CALLBACK (upload_log), page);
  adw_wrap_box_append (actions, view->upload);
#endif
  view->clean = log_button (C_ ("OtherLogsPage|", "Clean"), G_CALLBACK (clean_logs), page);
  view->reload = log_button (C_ ("OtherLogsPage|", "Reload"), G_CALLBACK (reload_log), page);
  adw_wrap_box_append (actions, view->clean);
  adw_wrap_box_append (actions, view->reload);
  gtk_box_append (GTK_BOX (page), GTK_WIDGET (actions));
  GtkBox *search = GTK_BOX (gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 6));
  log_search_init (&view->search, page, search, C_ ("OtherLogsPage|", "Search:"), C_ ("OtherLogsPage|", "Find"));
  gtk_box_append (GTK_BOX (page), GTK_WIDGET (search));

  g_autoptr (GFile) root = g_file_new_for_path (view->directory);
  mesh_file_watcher_set_root (view->watcher, root);
  mesh_file_watcher_set_filter (view->watcher, filter, data, destroy);
  g_signal_connect_object (view->watcher, "files-changed", G_CALLBACK (files_changed), page, 0);
  g_signal_connect_object (view->files, "notify::selected-item", G_CALLBACK (file_selected), page, 0);
  files_changed (view->watcher, page);
  return (MeshPageSpec){ .id = "logs", .title = C_ ("OtherLogsPage|", "Other logs"), .help = "Minecraft-Logs", .content = page, .opened = opened, .closed = closed };
}
