#include "BuildConfig.h"
#include "DesktopServices.h"
#include "net/Download.h"
#include "ui/Dialogs.h"

typedef struct
{
  GtkWidget *body;
  GtkCheckButton *variant;
  MeshSettings *settings;
  GCancellable *request;
  GTask *completion;
} UpdateDialog;

static const gchar *
tr (const gchar *message)
{
  return mesh_tr_context ("UpdateDialog|", message);
}

static UpdateDialog *
view_of (GtkWindow *window)
{
  return g_object_get_data (G_OBJECT (window), "mesh-update-dialog");
}

static void
view_free (gpointer data)
{
  UpdateDialog *view = data;
  g_cancellable_cancel (view->request);
  g_object_unref (view->request);
  g_clear_object (&view->settings);
  if (view->completion)
    {
      g_task_return_int (view->completion, MESH_UPDATE_DIALOG_LATER);
      g_object_unref (view->completion);
    }
  g_free (view);
}

static gboolean
web_url (const gchar *url)
{
  g_autoptr (GUri) uri = url ? g_uri_parse (url, G_URI_FLAGS_NONE, NULL) : NULL;
  const gchar *scheme = uri ? g_uri_get_scheme (uri) : NULL;
  return scheme && g_str_equal (scheme, "https") && g_uri_get_host (uri) && *g_uri_get_host (uri);
}

static void
link_opened (GtkWidget *widget, const gchar *uri, gpointer data)
{
  (void) data;
  if (!web_url (uri))
    return;
  g_autoptr (GError) error = NULL;
  if (!mesh_desktop_open_uri (uri, &error))
    mesh_custom_message_box_show (widget, mesh_tr ("Error"), error->message);
}

static const gchar *
member_string (JsonObject *object, const gchar *name)
{
  JsonNode *node = object ? json_object_get_member (object, name) : NULL;
  return node && JSON_NODE_HOLDS_VALUE (node) && json_node_get_value_type (node) == G_TYPE_STRING
             ? json_node_get_string (node)
             : NULL;
}

static void
commit_row (GString *html, JsonObject *commit)
{
  JsonNode *parents_node = json_object_get_member (commit, "parents");
  if (parents_node && JSON_NODE_HOLDS_ARRAY (parents_node) &&
      json_array_get_length (json_node_get_array (parents_node)) > 1)
    return;
  JsonNode *info = json_object_get_member (commit, "commit");
  const gchar *message = info && JSON_NODE_HOLDS_OBJECT (info) ? member_string (json_node_get_object (info), "message") : NULL;
  if (!message)
    return;
  g_autoptr (GRegex) pattern = g_regex_new ("^(GH-([0-9]+)|NOISSUE|SCRATCH) +", 0, 0, NULL);
  GMatchInfo *match = NULL;
  g_regex_match (pattern, message, 0, &match);
  g_autoptr (GMatchInfo) owned = match;
  g_autofree gchar *prefix = g_match_info_fetch (match, 1);
  g_autofree gchar *issue = g_match_info_fetch (match, 2);
  gint stop = 0;
  if (g_match_info_matches (match))
    g_match_info_fetch_pos (match, 0, NULL, &stop);
  const gchar *commit_url = member_string (commit, "html_url");
  g_autofree gchar *issue_url = issue && *issue ? g_strconcat ("https://github.com/Project-Tick/MeshMC/issues/", issue, NULL) : NULL;
  const gchar *url = issue_url ? issue_url : commit_url;
  g_autofree gchar *safe_url = web_url (url) ? g_markup_escape_text (url, -1) : NULL;
  g_string_append (html, "<tr><td>");
  if (safe_url)
    g_string_append_printf (html, "<a href=\"%s\">%s</a>", safe_url, prefix && *prefix ? prefix : "NOISSUE");
  else
    g_string_append (html, prefix && *prefix ? prefix : "NOISSUE");
  g_string_append (html, "</td><td>");
  g_auto (GStrv) lines = g_strsplit (message + stop, "\n", -1);
  for (guint i = 0; lines[i]; ++i)
    {
      g_autofree gchar *escaped = g_markup_escape_text (lines[i], -1);
      if (i)
        g_string_append (html, "<br/>");
      g_string_append (html, escaped);
    }
  g_string_append (html, "</td></tr>");
}

static gchar *
format_commits (GBytes *bytes, GError **error)
{
  g_autoptr (JsonNode) root = mesh_json_parse (bytes, TRUE, error);
  if (!root)
    return NULL;
  JsonObject *object = JSON_NODE_HOLDS_OBJECT (root) ? json_node_get_object (root) : NULL;
  const gchar *status = member_string (object, "status");
  if (!status)
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "Invalid changelog data");
      return NULL;
    }
  if (g_str_equal (status, "identical"))
    return g_strdup (mesh_tr ("<p>There are no code changes between your current version and the latest.</p>"));
  g_autoptr (GString) html = g_string_new (NULL);
  if (g_str_equal (status, "ahead"))
    g_string_append (html, mesh_tr ("<p>Following commits were added since last update:</p>"));
  else if (g_str_equal (status, "diverged"))
    {
      g_autofree gchar *behind = g_strdup_printf ("%" G_GINT64_FORMAT, json_object_get_int_member_with_default (object, "behind_by", 0));
      g_autofree gchar *ahead = g_strdup_printf ("%" G_GINT64_FORMAT, json_object_get_int_member_with_default (object, "ahead_by", 0));
      g_autofree gchar *intro = mesh_tr_format (NULL, "<p>The update removes %1 commits and adds the following %2:</p>",
                                                (const gchar *const[]){ behind, ahead, NULL });
      g_string_append (html, intro);
    }

  if (g_str_equal (status, "ahead") || g_str_equal (status, "diverged"))
    {
      JsonNode *commits = json_object_get_member (object, "commits");
      if (commits && JSON_NODE_HOLDS_ARRAY (commits))
        {
          JsonArray *items = json_node_get_array (commits);
          g_string_append (html, "<table>");
          for (guint i = json_array_get_length (items); i > 0; --i)
            {
              JsonNode *item = json_array_get_element (items, i - 1);
              if (JSON_NODE_HOLDS_OBJECT (item))
                commit_row (html, json_node_get_object (item));
            }
          g_string_append (html, "</table>");
        }
    }
  const gchar *url = member_string (object, "html_url");
  if (web_url (url))
    {
      g_autofree gchar *safe = g_markup_escape_text (url, -1);
      g_autofree gchar *link = mesh_tr_format (NULL, "<p>You can <a href=\"%1\">look at the changes on github</a>.</p>",
                                               (const gchar *const[]){ safe, NULL });
      g_string_append (html, link);
    }
  return g_string_free_and_steal (g_steal_pointer (&html));
}

static void
changelog_finished (GObject *source, GAsyncResult *result, gpointer data)
{
  GWeakRef *weak = data;
  g_autoptr (GtkWindow) window = g_weak_ref_get (weak);
  g_weak_ref_clear (weak);
  g_free (weak);
  g_autoptr (GError) error = NULL;
  g_autoptr (MeshNetResponse) response = mesh_net_action_run_finish (MESH_NET_ACTION (source), result, &error);
  if (!window || g_error_matches (error, G_IO_ERROR, G_IO_ERROR_CANCELLED))
    return;
  g_autofree gchar *html = response ? format_commits (response->body, &error) : NULL;
  if (!html)
    {
      g_autofree gchar *message = g_markup_escape_text (error ? error->message : "", -1);
      html = mesh_tr_format ("UpdateDialog|", "<p align=\"center\" <span style=\"font-size:22pt;\">Failed to fetch changelog... Error: %1</span></p>",
                             (const gchar *const[]){ message, NULL });
    }
  mesh_project_description_page_set_html (view_of (window)->body, html, NULL);
}

static void
update_now (GtkButton *button, GtkWindow *window)
{
  (void) button;
  UpdateDialog *view = view_of (window);
  g_autoptr (GTask) task = g_steal_pointer (&view->completion);
  if (task)
    g_task_return_int (task, view->variant && gtk_check_button_get_active (view->variant)
                                 ? MESH_UPDATE_DIALOG_ACCEPT_VARIANT
                                 : MESH_UPDATE_DIALOG_UPDATE);
  gtk_window_close (window);
}

static gboolean
close_requested (GtkWindow *window, gpointer data)
{
  (void) data;
  UpdateDialog *view = view_of (window);
  g_cancellable_cancel (view->request);
  mesh_gui_save_window_geometry (window, view->settings, "UpdateDialogGeometry", NULL);
  g_autoptr (GTask) task = g_steal_pointer (&view->completion);
  if (task)
    g_task_return_int (task, MESH_UPDATE_DIALOG_LATER);
  return FALSE;
}

void
mesh_update_dialog_choose (GtkWindow *parent, SoupSession *session, MeshSettings *settings, gboolean available, const gchar *target, const gchar *optional_move, const gchar *required_move, GAsyncReadyCallback callback, gpointer data)
{
  GtkWindow *window = GTK_WINDOW (adw_window_new ());
  gtk_window_set_transient_for (window, parent);
  gtk_window_set_destroy_with_parent (window, TRUE);
  gtk_window_set_modal (window, TRUE);
  gtk_window_set_title (window, tr ("MeshMC Update"));
  gtk_window_set_default_size (window, 640, 490);
  UpdateDialog *view = g_new0 (UpdateDialog, 1);
  view->settings = settings ? g_object_ref (settings) : NULL;
  view->request = g_cancellable_new ();
  view->completion = g_task_new (NULL, NULL, callback, data);
  g_object_set_data_full (G_OBJECT (window), "mesh-update-dialog", view, view_free);
  g_signal_connect (window, "close-request", G_CALLBACK (close_requested), NULL);

  GtkWidget *toolbar = adw_toolbar_view_new ();
  adw_toolbar_view_add_top_bar (ADW_TOOLBAR_VIEW (toolbar), adw_header_bar_new ());
  GtkWidget *box = gtk_box_new (GTK_ORIENTATION_VERTICAL, 8);
  gtk_widget_set_margin_start (box, 12);
  gtk_widget_set_margin_end (box, 12);
  gtk_widget_set_margin_top (box, 12);
  gtk_widget_set_margin_bottom (box, 12);
  adw_toolbar_view_set_content (ADW_TOOLBAR_VIEW (toolbar), box);
  adw_window_set_content (ADW_WINDOW (window), toolbar);

  GtkWidget *label = gtk_label_new (tr (available ? "A new update is available!" : "No updates found. You are running the latest version."));
  gtk_label_set_wrap (GTK_LABEL (label), TRUE);
  gtk_box_append (GTK_BOX (box), label);
  if (required_move)
    {
      GtkWidget *notice = gtk_label_new (required_move);
      gtk_label_set_wrap (GTK_LABEL (notice), TRUE);
      gtk_box_append (GTK_BOX (box), notice);
    }
  if (optional_move)
    {
      view->variant = GTK_CHECK_BUTTON (gtk_check_button_new_with_label (optional_move));
      gtk_check_button_set_active (view->variant, TRUE);
      gtk_box_append (GTK_BOX (box), GTK_WIDGET (view->variant));
    }
  view->body = mesh_project_description_page_new (NULL, NULL);
  mesh_project_description_page_set_link_handler (view->body, link_opened, NULL);
  gtk_widget_set_vexpand (view->body, TRUE);
  mesh_project_description_page_set_html (view->body, tr ("<center><h1>Loading changelog...</h1></center>"), NULL);
  gtk_box_append (GTK_BOX (box), view->body);

  GtkWidget *buttons = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 6);
  gtk_widget_set_halign (buttons, GTK_ALIGN_END);
  GtkWidget *later = gtk_button_new_with_label (tr (available ? "Don't update yet" : "Close"));
  gtk_box_append (GTK_BOX (buttons), later);
  if (available)
    {
      GtkWidget *now = gtk_button_new_with_label (tr ("Update now"));
      gtk_widget_add_css_class (now, "suggested-action");
      gtk_box_append (GTK_BOX (buttons), now);
      g_signal_connect_object (now, "clicked", G_CALLBACK (update_now), window, 0);
    }
  gtk_box_append (GTK_BOX (box), buttons);
  g_signal_connect_object (later, "clicked", G_CALLBACK (gtk_window_close), window, G_CONNECT_SWAPPED);
  mesh_gui_restore_window_geometry (window, settings, "UpdateDialogGeometry");

  g_autofree gchar *base = g_uri_escape_string (mesh_build_config.git_commit, NULL, FALSE);
  g_autofree gchar *head = g_uri_escape_string (target ? target : "develop", NULL, FALSE);
  g_autofree gchar *uri = g_strconcat ("https://api.github.com/repos/Project-Tick/MeshMC/compare/", base, "...", head, NULL);
  const MeshDownloadOptions options = { .uri = uri, .validation = { .has_maximum_size = TRUE, .maximum_size = 8 * 1024 * 1024 } };
  g_autoptr (MeshNetAction) action = mesh_download_new (session, &options);
  GWeakRef *weak = g_new0 (GWeakRef, 1);
  g_weak_ref_init (weak, window);
  mesh_net_action_run_async (action, view->request, NULL, NULL, changelog_finished, weak);
  gtk_window_present (window);
}

MeshUpdateDialogAction
mesh_update_dialog_finish (GAsyncResult *result, GError **error)
{
  gint result_code = g_task_propagate_int (G_TASK (result), error);
  return result_code < 0 ? MESH_UPDATE_DIALOG_LATER : (MeshUpdateDialogAction) result_code;
}
