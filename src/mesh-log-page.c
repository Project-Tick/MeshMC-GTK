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
#include "mesh-launch-task.h"
#include "mesh-log-pages.h"
#include "mesh-settings-page.h"

typedef struct
{
  MeshLogSearch search;
  MeshInstance *instance;
#ifdef MESH_MINECRAFT_HTTP
  SoupSession *session;
#endif
  GtkCheckButton *wrap, *track;
  GtkWidget *copy, *clear, *upload;
  void (*refresh) (GtkWidget *, gpointer);
  gpointer data;
  MeshLogModel *restored;
  gboolean initializing;
  gboolean initial;
} LaunchLogPage;

static LaunchLogPage *
view_for (GtkWidget *page)
{
  return g_object_get_data (G_OBJECT (page), "mesh-launch-log-page");
}

static void
free_view (gpointer data)
{
  LaunchLogPage *view = data;
  g_object_unref (view->instance);
  g_clear_object (&view->restored);
#ifdef MESH_MINECRAFT_HTTP
  g_clear_object (&view->session);
#endif
  g_free (view);
}

static MeshLogModel *
log_model (GtkWidget *page)
{
  return mesh_log_view_model (view_for (page)->search.view);
}

static gboolean
visible (GtkWidget *page)
{
  MeshLogModel *model = log_model (page);
  MeshInstance *instance = view_for (page)->instance;
  return mesh_instance_is_running (instance) || mesh_instance_last_launch (instance) > 0 || model != NULL;
}

static MeshLogModel *
restore_latest_log (MeshInstance *instance)
{
  const gchar *directory = mesh_instance_path (instance, MESH_INSTANCE_LOG_ROOT);
  if (!directory)
    return NULL;
  g_autofree gchar *path = g_build_filename (directory, "logs", "latest.log", NULL);
  if (!g_file_test (path, G_FILE_TEST_IS_REGULAR))
    return NULL;
  g_autoptr (GFile) file = g_file_new_for_path (path);
  g_autoptr (GFileInputStream) stream = g_file_read (file, NULL, NULL);
  if (!stream)
    return NULL;
  const gsize cap = 1024 * 1024;
  GSeekable *seek = G_SEEKABLE (stream);
  if (!g_seekable_seek (seek, 0, G_SEEK_END, NULL, NULL))
    return NULL;
  const goffset start = MAX (0, g_seekable_tell (seek) - (goffset) cap);
  if (!g_seekable_seek (seek, start, G_SEEK_SET, NULL, NULL))
    return NULL;
  g_autofree gchar *raw = g_malloc (cap);
  gsize size = 0;
  if (!g_input_stream_read_all (G_INPUT_STREAM (stream), raw, cap, &size, NULL, NULL) || !size)
    return NULL;
  g_autofree gchar *text = g_utf8_make_valid (raw, size);
  g_auto (GStrv) lines = g_strsplit (text, "\n", -1);
  MeshLogModel *model = mesh_log_model_new ();
  guint limit = mesh_instance_console_limit (instance);
  mesh_log_model_set_limit (model, limit ? limit : 100000, FALSE, NULL);
  for (guint i = start > 0 ? 1 : 0; lines[i]; ++i)
    {
      const gsize length = strlen (lines[i]);
      if (length > 0 && lines[i][length - 1] == '\r')
        lines[i][length - 1] = '\0';
      if (lines[i + 1] || *lines[i])
        mesh_log_model_append (model, mesh_instance_guess_level (instance, lines[i], MESH_LOG_MESSAGE), lines[i]);
    }
  return model;
}

static void
recheck (GtkWidget *page)
{
  LaunchLogPage *view = view_for (page);
  gboolean available = log_model (page) != NULL;
  gtk_widget_set_sensitive (view->copy, available);
  gtk_widget_set_sensitive (view->clear, available);
#ifdef MESH_MINECRAFT_HTTP
  gtk_widget_set_sensitive (view->upload, available && view->session);
#endif
  if (view->refresh)
    view->refresh (page, view->data);
}

static void
controls_changed (GtkCheckButton *button, GtkWidget *page)
{
  (void) button;
  LaunchLogPage *view = view_for (page);
  MeshLogModel *model = log_model (page);
  gboolean wrap = gtk_check_button_get_active (view->wrap);
  mesh_log_view_set_wrap (view->search.view, wrap);
  if (model && !view->initializing)
    {
      mesh_log_model_set_wrap (model, wrap);
      mesh_log_model_suspend (model, !gtk_check_button_get_active (view->track));
    }
}

static void
launch_changed (MeshInstance *instance, MeshLaunchTask *task, GtkWidget *page)
{
  (void) task;
  LaunchLogPage *view = view_for (page);
  MeshLogModel *old = log_model (page);
  MeshLogModel *model = mesh_instance_launch_log (instance);
  if (!model)
    model = view->restored;
  if (model == old)
    {
      recheck (page);
      return;
    }
  mesh_log_view_set_model (view->search.view, model);
  if (model)
    {
      if (view->initial)
        {
          view->initializing = TRUE;
          gtk_check_button_set_active (view->wrap, mesh_log_model_wrap (model));
          gtk_check_button_set_active (view->track, !mesh_log_model_suspended (model));
          view->initializing = FALSE;
        }
      controls_changed (NULL, page);
    }
  view->initial = FALSE;
  recheck (page);
}

static void
instance_changed (MeshInstance *instance, GtkWidget *page)
{
  (void) instance;
  recheck (page);
}

static gchar *
now (void)
{
  g_autoptr (GDateTime) time = g_date_time_new_now_local ();
  return g_date_time_format (time, "%a, %d %b %Y %T %z");
}

static void
copy_log (GtkButton *button, GtkWidget *page)
{
  (void) button;
  MeshLogModel *model = log_model (page);
  if (!model)
    return;
  g_autofree gchar *time = now ();
  g_autofree gchar *line = g_strdup_printf ("Clipboard copy at: %s", time);
  mesh_log_model_append (model, MESH_LOG_LAUNCHER, line);
  g_autofree gchar *text = mesh_log_model_to_text (model);
  mesh_gui_copy_text (page, text);
}

static void
bottom (GtkButton *button, GtkWidget *page)
{
  (void) button;
  mesh_log_view_scroll_to_bottom (view_for (page)->search.view);
}

static void
clear_answered (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (GtkWidget) page = data;
  AdwAlertDialog *dialog = ADW_ALERT_DIALOG (source);
  if (g_strcmp0 (adw_alert_dialog_choose_finish (dialog, result), "clear") != 0 || !log_model (page))
    return;
  GtkCheckButton *remember = GTK_CHECK_BUTTON (adw_alert_dialog_get_extra_child (dialog));
  if (gtk_check_button_get_active (remember))
    write_setting (page_settings (page), "ConfirmLogClear", g_variant_new_boolean (FALSE), NULL);
  mesh_log_model_clear (log_model (page));
}

static void
clear_log (GtkButton *button, GtkWidget *page)
{
  (void) button;
  if (!log_model (page))
    return;
  if (!setting_boolean (page_settings (page), "ConfirmLogClear"))
    {
      mesh_log_model_clear (log_model (page));
      return;
    }
  AdwAlertDialog *dialog = ADW_ALERT_DIALOG (adw_alert_dialog_new (C_ ("LogPage|", "Clear"),
                                                                   C_ ("LogPage|", "Do you really want to clear the log? What it shows now can't be brought back.")));
  adw_alert_dialog_add_responses (dialog, "cancel", _ ("No"), "clear", _ ("Yes"), NULL);
  adw_alert_dialog_set_response_appearance (dialog, "clear", ADW_RESPONSE_DESTRUCTIVE);
  adw_alert_dialog_set_close_response (dialog, "cancel");
  adw_alert_dialog_set_default_response (dialog, "cancel");
  GtkWidget *remember = gtk_check_button_new_with_label (C_ ("LogPage|", "Don't ask again"));
  adw_alert_dialog_set_extra_child (dialog, remember);
  adw_alert_dialog_choose (dialog, page, NULL, clear_answered, g_object_ref (page));
}

#ifdef MESH_MINECRAFT_HTTP
static void
uploaded (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) source;
  g_autoptr (MeshLogModel) model = data;
  g_autofree gchar *link = mesh_gui_upload_paste_finish (result, NULL);
  g_autofree gchar *line = link ? g_strdup_printf ("%s: Log uploaded to: %s", mesh_build_config.launcher_name, link) : g_strdup_printf ("%s: Log upload failed!", mesh_build_config.launcher_name);
  mesh_log_model_append (model, link ? MESH_LOG_LAUNCHER : MESH_LOG_ERROR, line);
}

static void
upload_answered (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (GtkWidget) page = data;
  const gchar *response = adw_alert_dialog_choose_finish (ADW_ALERT_DIALOG (source), result);
  MeshLogModel *model = log_model (page);
  if (g_strcmp0 (response, "upload") != 0 || !model || !gtk_widget_get_root (page))
    return;
  g_autofree gchar *time = now ();
  g_autofree gchar *line = g_strdup_printf ("%s: Log upload triggered at: %s", mesh_build_config.launcher_name, time);
  mesh_log_model_append (model, MESH_LOG_LAUNCHER, line);
  g_autofree gchar *text = mesh_log_model_to_text (model);
  mesh_gui_upload_paste_async (page, view_for (page)->session, page_settings (page), text, NULL, uploaded, g_object_ref (model));
}

static void
upload_log (GtkButton *button, GtkWidget *page)
{
  (void) button;
  if (!log_model (page))
    return;
  AdwAlertDialog *dialog = log_upload_confirmation (C_ ("LogPage|", "Log upload"), C_ ("LogPage|", "Are you sure you want to upload this log file?"));
  adw_alert_dialog_choose (dialog, page, NULL, upload_answered, g_object_ref (page));
}
#endif

MeshPageSpec
mesh_log_page_new (MeshInstance *instance, MeshSettings *settings, SoupSession *session, void (*refresh) (GtkWidget *, gpointer), gpointer data)
{
  GtkWidget *page = gtk_box_new (GTK_ORIENTATION_VERTICAL, 6);
  page_set_settings (page, settings);
  LaunchLogPage *view = g_new0 (LaunchLogPage, 1);
  view->instance = g_object_ref (instance);
  view->refresh = refresh;
  view->data = data;
  view->initial = TRUE;
  if (!mesh_instance_launch_log (instance))
    view->restored = restore_latest_log (instance);
#ifdef MESH_MINECRAFT_HTTP
  view->session = session ? g_object_ref (session) : NULL;
#else
  (void) session;
#endif
  g_object_set_data_full (G_OBJECT (page), "mesh-launch-log-page", view, free_view);
  view->search.view = mesh_log_view_new ();
  gtk_widget_set_vexpand (view->search.view, TRUE);
  gtk_box_append (GTK_BOX (page), view->search.view);
  mesh_log_view_bind_font (view->search.view, settings);
  AdwWrapBox *actions = ADW_WRAP_BOX (adw_wrap_box_new ());
  adw_wrap_box_set_child_spacing (actions, 8);
  adw_wrap_box_set_line_spacing (actions, 8);
  view->track = GTK_CHECK_BUTTON (gtk_check_button_new_with_label (C_ ("LogPage|", "Keep updating")));
  view->wrap = GTK_CHECK_BUTTON (gtk_check_button_new_with_label (C_ ("LogPage|", "Wrap lines")));
  gtk_check_button_set_active (view->track, TRUE);
  adw_wrap_box_append (actions, GTK_WIDGET (view->track));
  adw_wrap_box_append (actions, GTK_WIDGET (view->wrap));
  view->copy = log_button (C_ ("LogPage|", "Copy"), G_CALLBACK (copy_log), page);
  adw_wrap_box_append (actions, view->copy);
#ifdef MESH_MINECRAFT_HTTP
  view->upload = log_button (C_ ("LogPage|", "Upload"), G_CALLBACK (upload_log), page);
  adw_wrap_box_append (actions, view->upload);
#endif
  view->clear = log_button (C_ ("LogPage|", "Clear"), G_CALLBACK (clear_log), page);
  adw_wrap_box_append (actions, view->clear);
  gtk_box_append (GTK_BOX (page), GTK_WIDGET (actions));
  GtkBox *search = GTK_BOX (gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 8));
  log_search_init (&view->search, page, search, C_ ("LogPage|", "Search:"), C_ ("LogPage|", "Find"));
  gtk_box_append (search, log_button (C_ ("LogPage|", "Bottom"), G_CALLBACK (bottom), page));
  gtk_box_append (GTK_BOX (page), GTK_WIDGET (search));
  g_signal_connect_object (view->track, "toggled", G_CALLBACK (controls_changed), page, 0);
  g_signal_connect_object (view->wrap, "toggled", G_CALLBACK (controls_changed), page, 0);
  g_signal_connect_object (instance, "launch-task-changed", G_CALLBACK (launch_changed), page, 0);
  g_signal_connect_object (instance, "properties-changed", G_CALLBACK (instance_changed), page, 0);
  launch_changed (instance, mesh_instance_launch_task (instance), page);
  return (MeshPageSpec){ .id = "console", .title = C_ ("LogPage|", "Minecraft Log"), .help = "Minecraft-Logs", .content = page, .should_display = visible };
}
