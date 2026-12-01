#include "BuildConfig.h"
#include "launch/LaunchTask.h"
#include "ui/pages/LogPages.h"
#include "ui/pages/SettingsPage.h"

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
  gulong model_handler;
  gboolean initializing;
  gboolean initial;
} LaunchLogPage;

static const gchar *
tr (const gchar *text)
{
  return mesh_tr_context ("LogPage|", text);
}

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
  return mesh_instance_is_running (view_for (page)->instance) ||
    (model && g_list_model_get_n_items (mesh_log_model_items (model)));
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
model_changed (GListModel *items, guint position, guint removed, guint added, GtkWidget *page)
{
  if (g_list_model_get_n_items (items) == added || !g_list_model_get_n_items (items))
    recheck (page);
  (void) position;
  (void) removed;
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
  if (model == old)
    {
      recheck (page);
      return;
    }
  if (old)
    g_clear_signal_handler (&view->model_handler, mesh_log_model_items (old));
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
      view->model_handler = g_signal_connect_object (mesh_log_model_items (model), "items-changed", G_CALLBACK (model_changed), page, 0);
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
  AdwAlertDialog *dialog = ADW_ALERT_DIALOG (adw_alert_dialog_new (tr ("Clear"),
    tr ("Do you really want to clear the log? What it shows now can't be brought back.")));
  adw_alert_dialog_add_responses (dialog, "cancel", mesh_tr ("No"), "clear", mesh_tr ("Yes"), NULL);
  adw_alert_dialog_set_response_appearance (dialog, "clear", ADW_RESPONSE_DESTRUCTIVE);
  adw_alert_dialog_set_close_response (dialog, "cancel");
  adw_alert_dialog_set_default_response (dialog, "cancel");
  GtkWidget *remember = gtk_check_button_new_with_label (tr ("Don't ask again"));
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
  g_autofree gchar *line = link ? g_strdup_printf ("%s: Log uploaded to: %s", mesh_build_config.launcher_name, link) :
    g_strdup_printf ("%s: Log upload failed!", mesh_build_config.launcher_name);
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
  AdwAlertDialog *dialog = log_upload_confirmation (tr ("Log upload"), tr ("Are you sure you want to upload this log file?"));
  adw_alert_dialog_choose (dialog, page, NULL, upload_answered, g_object_ref (page));
}
#endif

void
mesh_log_page_set_colors (GtkWidget *page, GHashTable *colors)
{
  MeshSettings *settings = page_settings (page);
  g_autofree gchar *font = setting_string (settings, "ConsoleFont");
  gint size = setting_integer (settings, "ConsoleFontSize");
  mesh_log_view_set_style (view_for (page)->search.view, *font ? font : NULL, size > 0 ? size : 11, colors);
}

MeshPageSpec
mesh_log_page_new (MeshInstance *instance, MeshSettings *settings, SoupSession *session, GHashTable *colors,
                    void (*refresh) (GtkWidget *, gpointer), gpointer data)
{
  GtkWidget *page = gtk_box_new (GTK_ORIENTATION_VERTICAL, 6);
  page_set_settings (page, settings);
  LaunchLogPage *view = g_new0 (LaunchLogPage, 1);
  view->instance = g_object_ref (instance);
  view->refresh = refresh;
  view->data = data;
  view->initial = TRUE;
#ifdef MESH_MINECRAFT_HTTP
  view->session = session ? g_object_ref (session) : NULL;
#else
  (void) session;
#endif
  g_object_set_data_full (G_OBJECT (page), "mesh-launch-log-page", view, free_view);
  view->search.view = mesh_log_view_new ();
  gtk_widget_set_vexpand (view->search.view, TRUE);
  gtk_box_append (GTK_BOX (page), view->search.view);
  mesh_log_page_set_colors (page, colors);
  GtkBox *actions = GTK_BOX (gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 8));
  view->track = GTK_CHECK_BUTTON (gtk_check_button_new_with_label (tr ("Keep updating")));
  view->wrap = GTK_CHECK_BUTTON (gtk_check_button_new_with_label (tr ("Wrap lines")));
  gtk_check_button_set_active (view->track, TRUE);
  gtk_box_append (actions, GTK_WIDGET (view->track));
  gtk_box_append (actions, GTK_WIDGET (view->wrap));
  GtkWidget *spacer = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 0);
  gtk_widget_set_hexpand (spacer, TRUE);
  gtk_box_append (actions, spacer);
  view->copy = log_button (actions, tr ("Copy"), G_CALLBACK (copy_log), page);
#ifdef MESH_MINECRAFT_HTTP
  view->upload = log_button (actions, tr ("Upload"), G_CALLBACK (upload_log), page);
#endif
  view->clear = log_button (actions, tr ("Clear"), G_CALLBACK (clear_log), page);
  gtk_box_append (GTK_BOX (page), GTK_WIDGET (actions));
  GtkBox *search = GTK_BOX (gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 8));
  log_search_init (&view->search, page, search, tr ("Search:"), tr ("Find"));
  log_button (search, tr ("Bottom"), G_CALLBACK (bottom), page);
  gtk_box_append (GTK_BOX (page), GTK_WIDGET (search));
  g_signal_connect_object (view->track, "toggled", G_CALLBACK (controls_changed), page, 0);
  g_signal_connect_object (view->wrap, "toggled", G_CALLBACK (controls_changed), page, 0);
  g_signal_connect_object (instance, "launch-task-changed", G_CALLBACK (launch_changed), page, 0);
  g_signal_connect_object (instance, "properties-changed", G_CALLBACK (instance_changed), page, 0);
  launch_changed (instance, mesh_instance_launch_task (instance), page);
  return (MeshPageSpec) { .id = "console", .title = tr ("Minecraft Log"), .help = "Minecraft-Logs",
                          .content = page, .should_display = visible };
}
