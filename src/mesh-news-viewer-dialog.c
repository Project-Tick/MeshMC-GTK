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
#include "mesh-modrinth-content-model.h"

typedef struct
{
  MeshNewsChecker *checker;
  GtkWidget *sidebar;
  GtkListBox *list;
  GtkLabel *title;
  GtkWidget *body;
  GtkButton *toggle;
  GtkWidget *open;
  gchar *url;
} NewsDialog;

static NewsDialog *
news_widgets (GtkWindow *window)
{
  return g_object_get_data (G_OBJECT (window), "mesh-news-dialog");
}

static void
free_news (gpointer data)
{
  NewsDialog *news = data;
  g_object_unref (news->checker);
  g_free (news->url);
  g_free (news);
}

static gboolean
is_web (const gchar *value)
{
  g_autoptr (GUri) uri = value ? g_uri_parse (value, G_URI_FLAGS_PARSE_RELAXED, NULL) : NULL;
  const gchar *scheme = uri ? g_uri_get_scheme (uri) : NULL;
  return scheme && (g_str_equal (scheme, "http") || g_str_equal (scheme, "https")) && g_uri_get_host (uri) && *g_uri_get_host (uri);
}

static void
open_link (GtkWidget *widget, const gchar *uri, gpointer data)
{
  (void) data;
  if (!is_web (uri))
    return;
  g_autoptr (GError) error = NULL;
  if (!mesh_desktop_open_uri (uri, &error))
    mesh_custom_message_box_show (widget, _ ("Error"), error->message);
}

static void
open_clicked (GtkButton *button, GtkWindow *window)
{
  open_link (GTK_WIDGET (button), news_widgets (window)->url, NULL);
}

static void
set_list_visible (NewsDialog *news, gboolean visible)
{
  gtk_widget_set_visible (news->sidebar, visible);
  gtk_button_set_label (news->toggle, (visible ? C_ ("NewsViewerDialog|", "Hide article list") : C_ ("NewsViewerDialog|", "Show article list")));
}

static void
toggle_clicked (GtkButton *button, GtkWindow *window)
{
  (void) button;
  NewsDialog *news = news_widgets (window);
  set_list_visible (news, !gtk_widget_get_visible (news->sidebar));
}

static void
article_selected (GtkListBox *list, GtkListBoxRow *row, GtkWindow *window)
{
  (void) list;
  NewsDialog *news = news_widgets (window);
  MeshNewsEntry *entry = row ? g_object_get_data (G_OBJECT (row), "mesh-news-entry") : NULL;
  const gchar *url = entry ? mesh_news_entry_link (entry) : NULL;
  g_set_str (&news->url, is_web (url) ? url : NULL);
  gtk_widget_set_sensitive (news->open, news->url != NULL);
  if (!entry)
    {
      gtk_label_set_text (news->title, (mesh_news_checker_loading (news->checker) ? C_ ("NewsViewerDialog|", "Loading news...") : C_ ("NewsViewerDialog|", "No news available.")));
      mesh_project_description_page_set_html (news->body, NULL, NULL);
      return;
    }
  const gchar *title = mesh_news_entry_title (entry);
  gtk_label_set_text (news->title, title && *title ? title : C_ ("NewsViewerDialog|", "Untitled"));
  const gchar *text = mesh_news_entry_content (entry);
  if (!text || !*text)
    {
      g_autofree gchar *escaped = g_markup_escape_text (C_ ("NewsViewerDialog|", "No content."), -1);
      mesh_project_description_page_set_html (news->body, escaped, news->url);
    }
  else if (g_regex_match_simple ("<[a-zA-Z][^>]*>", text, 0, 0))
    mesh_project_description_page_set_html (news->body, text, news->url);
  else
    {
      g_autofree gchar *html = mesh_modrinth_render_description (text);
      mesh_project_description_page_set_html (news->body, html, news->url);
    }
}

static void
reload (MeshNewsChecker *checker, GtkWindow *window)
{
  NewsDialog *news = news_widgets (window);
  GtkWidget *first;
  while ((first = gtk_widget_get_first_child (GTK_WIDGET (news->list))))
    gtk_list_box_remove (news->list, first);
  GListModel *items = mesh_news_checker_items (checker);
  const guint count = g_list_model_get_n_items (items);
  for (guint i = 0; i < count; ++i)
    {
      MeshNewsEntry *entry = g_list_model_get_item (items, i);
      GtkWidget *row = gtk_list_box_row_new ();
      const gchar *title = mesh_news_entry_title (entry);
      GtkWidget *label = gtk_label_new (title && *title ? title : C_ ("NewsViewerDialog|", "Untitled"));
      gtk_label_set_ellipsize (GTK_LABEL (label), PANGO_ELLIPSIZE_END);
      gtk_label_set_xalign (GTK_LABEL (label), 0.0f);
      gtk_list_box_row_set_child (GTK_LIST_BOX_ROW (row), label);
      g_object_set_data_full (G_OBJECT (row), "mesh-news-entry", entry, g_object_unref);
      gtk_list_box_append (news->list, row);
    }
  if (count)
    gtk_list_box_select_row (news->list, gtk_list_box_get_row_at_index (news->list, 0));
  else
    article_selected (news->list, NULL, window);
}

static void
reload_failed (MeshNewsChecker *checker, const gchar *error, GtkWindow *window)
{
  (void) error;
  reload (checker, window);
}

GtkWindow *
mesh_news_viewer_dialog_new (GtkWindow *parent, MeshNewsChecker *checker, gboolean show_articles)
{
  GtkWindow *window = GTK_WINDOW (adw_window_new ());
  gtk_window_set_transient_for (window, parent);
  gtk_window_set_destroy_with_parent (window, TRUE);
  gtk_window_set_title (window, C_ ("NewsViewerDialog|", "News"));
  gtk_window_set_default_size (window, 800, 500);
  NewsDialog *news = g_new0 (NewsDialog, 1);
  news->checker = g_object_ref (checker);
  g_object_set_data_full (G_OBJECT (window), "mesh-news-dialog", news, free_news);
  GtkWidget *toolbars = adw_toolbar_view_new ();
  adw_toolbar_view_add_top_bar (ADW_TOOLBAR_VIEW (toolbars), adw_header_bar_new ());
  GtkWidget *paned = gtk_paned_new (GTK_ORIENTATION_HORIZONTAL);
  gtk_paned_set_position (GTK_PANED (paned), 220);
  gtk_paned_set_resize_start_child (GTK_PANED (paned), FALSE);
  adw_toolbar_view_set_content (ADW_TOOLBAR_VIEW (toolbars), paned);
  adw_window_set_content (ADW_WINDOW (window), toolbars);

  news->sidebar = gtk_scrolled_window_new ();
  gtk_scrolled_window_set_policy (GTK_SCROLLED_WINDOW (news->sidebar), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
  news->list = GTK_LIST_BOX (gtk_list_box_new ());
  gtk_widget_add_css_class (GTK_WIDGET (news->list), "navigation-sidebar");
  gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (news->sidebar), GTK_WIDGET (news->list));
  gtk_paned_set_start_child (GTK_PANED (paned), news->sidebar);

  GtkWidget *article = gtk_box_new (GTK_ORIENTATION_VERTICAL, 8);
  gtk_widget_set_margin_top (article, 12);
  gtk_widget_set_margin_start (article, 12);
  gtk_widget_set_margin_end (article, 12);
  news->title = GTK_LABEL (gtk_label_new (NULL));
  gtk_label_set_xalign (news->title, 0.0f);
  gtk_label_set_wrap (news->title, TRUE);
  gtk_widget_add_css_class (GTK_WIDGET (news->title), "title-2");
  gtk_box_append (GTK_BOX (article), GTK_WIDGET (news->title));
  news->body = mesh_project_description_page_new (NULL, NULL);
  gtk_widget_set_vexpand (news->body, TRUE);
  mesh_project_description_page_set_link_handler (news->body, open_link, NULL);
  gtk_box_append (GTK_BOX (article), news->body);
  gtk_paned_set_end_child (GTK_PANED (paned), article);

  GtkWidget *buttons = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 6);
  gtk_widget_set_margin_start (buttons, 12);
  gtk_widget_set_margin_end (buttons, 12);
  gtk_widget_set_margin_top (buttons, 6);
  gtk_widget_set_margin_bottom (buttons, 12);
  news->toggle = GTK_BUTTON (gtk_button_new ());
  news->open = gtk_button_new_with_label (C_ ("NewsViewerDialog|", "Open in browser"));
  GtkWidget *spacer = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 0);
  gtk_widget_set_hexpand (spacer, TRUE);
  GtkWidget *close = gtk_button_new_with_label (_ ("Close"));
  gtk_box_append (GTK_BOX (buttons), GTK_WIDGET (news->toggle));
  gtk_box_append (GTK_BOX (buttons), news->open);
  gtk_box_append (GTK_BOX (buttons), spacer);
  gtk_box_append (GTK_BOX (buttons), close);
  adw_toolbar_view_add_bottom_bar (ADW_TOOLBAR_VIEW (toolbars), buttons);
  g_signal_connect_object (close, "clicked", G_CALLBACK (gtk_window_close), window, G_CONNECT_SWAPPED);
  g_signal_connect_object (news->toggle, "clicked", G_CALLBACK (toggle_clicked), window, 0);
  g_signal_connect_object (news->open, "clicked", G_CALLBACK (open_clicked), window, 0);
  g_signal_connect_object (news->list, "row-selected", G_CALLBACK (article_selected), window, 0);
  g_signal_connect_object (checker, "news-loaded", G_CALLBACK (reload), window, 0);
  g_signal_connect_object (checker, "news-loading-failed", G_CALLBACK (reload_failed), window, 0);
  set_list_visible (news, show_articles);
  reload (checker, window);
  return window;
}
