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
  MeshMinecraftInstance *instance;
  MeshSettings *settings;
  MeshModMetadataIndex *installed;
  MeshContentType type;
  GtkWidget *pages;
  AdwHeaderBar *header;
  GtkWidget *cancel, *review, *help;
  GtkWidget *page[2];
  MeshDownloadProviderActions provider[2];
  GPtrArray *items;
  GTask *completion;
  gboolean confirmed;
  gboolean asking;
} ContentDialog;

static ContentDialog *
view_of (GtkWindow *window)
{
  return g_object_get_data (G_OBJECT (window), "mesh-content-dialog");
}

static void
view_free (gpointer data)
{
  ContentDialog *view = data;
  g_object_unref (view->instance);
  g_clear_object (&view->settings);
  g_clear_object (&view->installed);
  g_ptr_array_unref (view->items);
  if (view->completion)
    {
      g_task_return_pointer (view->completion, NULL, NULL);
      g_object_unref (view->completion);
    }
  g_free (view);
}

static const gchar *
geometry_key (MeshContentType type)
{
  const gchar *const keys[] = { "ModDownloadGeometry", "RPDownloadGeometry", "ShaderDownloadGeometry", "DataPackDownloadGeometry" };
  return (guint) type < G_N_ELEMENTS (keys) ? keys[type] : keys[0];
}

static void
queue_changed (ContentDialog *view)
{
  g_autoptr (GPtrArray) names = g_ptr_array_new ();
  for (guint i = 0; i < view->items->len; ++i)
    {
      MeshDownloadItem *item = view->items->pdata[i];
      g_ptr_array_add (names, item->origin->name);
    }
  g_ptr_array_add (names, NULL);
  for (guint i = 0; i < G_N_ELEMENTS (view->page); ++i)
    if (view->page[i] && view->provider[i].set_selected)
      view->provider[i].set_selected (view->page[i], (const gchar *const *) names->pdata);
  gtk_widget_set_sensitive (view->review, view->items->len > 0);
}

static gint
find_queued (ContentDialog *view, const gchar *name)
{
  g_autofree gchar *normalized = mesh_mod_normalize_name (name);
  for (guint i = 0; i < view->items->len; ++i)
    {
      MeshDownloadItem *item = view->items->pdata[i];
      g_autofree gchar *key = mesh_mod_normalize_name (item->origin->name);
      if (g_strcmp0 (normalized, key) == 0)
        return (gint) i;
    }
  return -1;
}

gboolean
mesh_download_content_dialog_queued (GtkWindow *window, const gchar *name)
{
  return find_queued (view_of (window), name) >= 0;
}

void
mesh_download_content_dialog_queue (GtkWindow *window, const MeshDownloadItem *item)
{
  ContentDialog *view = view_of (window);
  if (find_queued (view, item->origin->name) < 0)
    {
      g_ptr_array_add (view->items, mesh_download_item_copy (item));
      queue_changed (view);
    }
}

void
mesh_download_content_dialog_unqueue (GtkWindow *window, const gchar *name)
{
  ContentDialog *view = view_of (window);
  gint position = find_queued (view, name);
  if (position >= 0)
    {
      g_ptr_array_remove_index (view->items, position);
      queue_changed (view);
    }
}

void
mesh_download_content_dialog_set_installed (GtkWindow *window, MeshModMetadataIndex *installed)
{
  ContentDialog *view = view_of (window);
  g_set_object (&view->installed, installed);
  for (guint i = 0; i < G_N_ELEMENTS (view->page); ++i)
    if (view->page[i] && view->provider[i].set_installed)
      view->provider[i].set_installed (view->page[i], installed);
}

gchar *
mesh_download_content_dialog_installed_version (GtkWindow *window, const gchar *provider, const gchar *project)
{
  ContentDialog *view = view_of (window);
  g_autoptr (MeshModOrigin) origin = view->installed && provider && *provider && project && *project
                                         ? mesh_mod_metadata_index_find_project (view->installed, provider, project)
                                         : NULL;
  return origin ? g_strdup (origin->version_id) : NULL;
}

static void
page_changed (GtkWidget *pages, GtkWidget *previous, GtkWidget *current, gpointer data)
{
  (void) pages;
  GtkWindow *window = data;
  ContentDialog *view = view_of (window);
  if (!previous || !current)
    return;
  guint left = previous == view->page[MESH_CONTENT_MODRINTH] ? MESH_CONTENT_MODRINTH : MESH_CONTENT_CURSEFORGE;
  guint right = current == view->page[MESH_CONTENT_MODRINTH] ? MESH_CONTENT_MODRINTH : MESH_CONTENT_CURSEFORGE;
  const gchar *term = view->provider[left].search_term ? view->provider[left].search_term (previous) : NULL;
  if (term && view->provider[right].set_search_term)
    view->provider[right].set_search_term (current, term);
}

void
mesh_download_content_dialog_add_provider (GtkWindow *window, MeshContentProvider provider, const MeshPageSpec *page, const MeshDownloadProviderActions *actions)
{
  ContentDialog *view = view_of (window);
  g_return_if_fail ((guint) provider < G_N_ELEMENTS (view->page));
  view->page[provider] = page->content;
  view->provider[provider] = *actions;
  mesh_page_container_add (view->pages, page);
  if (view->installed && actions->set_installed)
    actions->set_installed (page->content, view->installed);
}

static gboolean
open_project (GtkWindow *window, MeshContentProvider provider, const gchar *id, gboolean reinstall)
{
  ContentDialog *view = view_of (window);
  if (!view->page[provider] || !view->provider[provider].open_project || !id || !*id)
    return FALSE;
  mesh_page_container_select (view->pages, mesh_content_provider_id (provider));
  view->provider[provider].open_project (view->page[provider], id, reinstall);
  return TRUE;
}

gboolean
mesh_download_content_dialog_change_version (GtkWindow *window, MeshContentProvider provider, const gchar *id, const gchar *name)
{
  ContentDialog *view = view_of (window);
  if (!open_project (window, provider, id, TRUE))
    return FALSE;
  g_autofree gchar *title = mesh_format (C_ ("DownloadContentDialog|", "Change %1 version"), (const gchar *const[]){ name, NULL });
  gtk_window_set_title (window, title);
  mesh_page_container_set_sidebar_visible (view->pages, FALSE);
  gtk_window_set_default_widget (window, NULL);
  gtk_widget_set_visible (view->cancel, FALSE);
  gtk_widget_set_visible (view->review, FALSE);
  gtk_widget_set_visible (view->help, FALSE);
  adw_header_bar_set_show_start_title_buttons (view->header, TRUE);
  adw_header_bar_set_show_end_title_buttons (view->header, TRUE);
  return TRUE;
}

gboolean
mesh_download_content_dialog_open_link (GtkWindow *window, const gchar *url)
{
  ContentDialog *view = view_of (window);
  g_autoptr (GUri) uri = g_uri_parse (url, G_URI_FLAGS_PARSE_RELAXED, NULL);
  if (!uri)
    return FALSE;
  const gchar *host = g_uri_get_host (uri);
  const gchar *path = g_uri_get_path (uri);
  const gchar *scheme = g_uri_get_scheme (uri);
  if (!host || !path || !scheme || !(g_str_equal (scheme, "http") || g_str_equal (scheme, "https")))
    return FALSE;
  if (g_str_has_prefix (host, "www."))
    host += 4;
  const gchar *const paths[] = { "/minecraft/mc-mods/", "/minecraft/texture-packs/", "/minecraft/shaders/", "/minecraft/data-packs/" };
  g_autofree gchar *modrinth = g_strdup_printf ("/%s/", mesh_content_type_id (view->type));
  MeshContentProvider provider;
  const gchar *prefix;
  if (g_ascii_strcasecmp (host, "modrinth.com") == 0)
    {
      provider = MESH_CONTENT_MODRINTH;
      prefix = modrinth;
    }
  else if (g_ascii_strcasecmp (host, "curseforge.com") == 0)
    {
      provider = MESH_CONTENT_CURSEFORGE;
      prefix = paths[view->type];
    }
  else if (g_ascii_strcasecmp (host, "minecraft.curseforge.com") == 0)
    {
      provider = MESH_CONTENT_CURSEFORGE;
      prefix = "/projects/";
    }
  else
    return FALSE;
  if (!g_str_has_prefix (path, prefix))
    return FALSE;
  const gchar *slug = path + strlen (prefix);
  gsize length = strlen (slug);
  if (length && slug[length - 1] == '/')
    --length;
  g_autofree gchar *name = g_strndup (slug, length);
  return *name && !strchr (name, '/') && open_project (window, provider, name, FALSE);
}

static void
review_clicked (GtkButton *button, GtkWindow *window)
{
  (void) button;
  mesh_download_content_dialog_accept (window);
}

void
mesh_download_content_dialog_accept (GtkWindow *window)
{
  ContentDialog *view = view_of (window);
  if (!view->items->len)
    return;
  view->confirmed = TRUE;
  g_autoptr (GTask) completion = g_steal_pointer (&view->completion);
  if (completion)
    g_task_return_pointer (completion, g_ptr_array_ref (view->items), (GDestroyNotify) g_ptr_array_unref);
  gtk_window_close (window);
}

static void
confirm_close (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (GtkWindow) window = data;
  ContentDialog *view = view_of (window);
  view->asking = FALSE;
  if (g_strcmp0 (adw_alert_dialog_choose_finish (ADW_ALERT_DIALOG (source), result), "discard") == 0)
    {
      view->confirmed = TRUE;
      gtk_window_close (window);
    }
}

static gboolean
close_requested (GtkWindow *window, gpointer data)
{
  (void) data;
  ContentDialog *view = view_of (window);
  if (!view->confirmed && mesh_gui_close_visible_dialog (window))
    return TRUE;
  if (!view->confirmed && view->items->len)
    {
      if (!view->asking)
        {
          view->asking = TRUE;
          const gchar *format = g_dngettext (GETTEXT_PACKAGE,
                                             "%u selected item will be removed from the download queue.",
                                             "%u selected items will be removed from the download queue.", view->items->len);
          g_autofree gchar *message = g_strdup_printf (format, view->items->len);
          AdwAlertDialog *dialog = ADW_ALERT_DIALOG (adw_alert_dialog_new (_ ("Discard Download Selection?"), message));
          adw_alert_dialog_add_responses (dialog, "cancel", _ ("Cancel"), "discard", _ ("Discard"), NULL);
          adw_alert_dialog_set_close_response (dialog, "cancel");
          adw_alert_dialog_set_default_response (dialog, "cancel");
          adw_alert_dialog_choose (dialog, GTK_WIDGET (window), NULL, confirm_close, g_object_ref (window));
        }
      return TRUE;
    }
  mesh_gui_save_window_geometry (window, view->settings, geometry_key (view->type), NULL);
  g_autoptr (GTask) completion = g_steal_pointer (&view->completion);
  if (completion)
    g_task_return_pointer (completion, NULL, NULL);
  return FALSE;
}

static void
show_help (GtkButton *button, GtkWindow *window)
{
  g_autoptr (GError) error = NULL;
  if (!mesh_page_container_help (view_of (window)->pages, &error) && error)
    mesh_custom_message_box_show (GTK_WIDGET (button), _ ("Error"), error->message);
}

static gboolean
key_pressed (GtkEventControllerKey *key, guint val, guint code, GdkModifierType modifiers, GtkWindow *window)
{
  (void) key;
  (void) code;
  if (adw_window_get_visible_dialog (ADW_WINDOW (window)))
    return FALSE;
  if (val == GDK_KEY_Escape && !(modifiers & gtk_accelerator_get_default_mod_mask ()))
    {
      gtk_window_close (window);
      return TRUE;
    }
  GtkWidget *review = view_of (window)->review;
  if ((val == GDK_KEY_Return || val == GDK_KEY_KP_Enter) && (modifiers & GDK_CONTROL_MASK) &&
      gtk_widget_get_visible (review) && gtk_widget_is_sensitive (review))
    {
      mesh_download_content_dialog_accept (window);
      return TRUE;
    }
  return FALSE;
}

GtkWindow *
mesh_download_content_dialog_new (GtkWindow *parent, MeshMinecraftInstance *instance, MeshSettings *settings, MeshContentType type)
{
  GtkWindow *window = GTK_WINDOW (adw_window_new ());
  gtk_window_set_modal (window, TRUE);
  gtk_window_set_transient_for (window, parent);
  gtk_window_set_destroy_with_parent (window, TRUE);
  const gchar *contents = _ (mesh_content_type_label (type));
  g_autofree gchar *title = mesh_format (C_ ("DownloadContentDialog|", "Download %1"), (const gchar *const[]){ contents, NULL });
  gtk_window_set_title (window, title);
  gtk_window_set_default_size (window, parent ? MAX (gtk_widget_get_width (GTK_WIDGET (parent)) / 2, 700) : 900,
                               parent ? MAX (gtk_widget_get_height (GTK_WIDGET (parent)) * 3 / 4, 500) : 600);
  ContentDialog *view = g_new0 (ContentDialog, 1);
  view->instance = g_object_ref (instance);
  view->settings = settings ? g_object_ref (settings) : NULL;
  view->type = type;
  view->items = g_ptr_array_new_with_free_func ((GDestroyNotify) mesh_download_item_free);
  g_object_set_data_full (G_OBJECT (window), "mesh-content-dialog", view, view_free);
  view->pages = mesh_page_container_new ();
  MeshThemeManager *themes = mesh_gui_window_theme (parent);
  mesh_gui_set_window_theme (window, themes);
  mesh_page_container_set_theme (view->pages, themes);
  mesh_page_container_set_callbacks (view->pages, page_changed, NULL, window);

  GtkWidget *toolbar = adw_toolbar_view_new ();
  view->header = ADW_HEADER_BAR (adw_header_bar_new ());
  adw_header_bar_set_show_start_title_buttons (view->header, FALSE);
  adw_header_bar_set_show_end_title_buttons (view->header, FALSE);
  adw_toolbar_view_add_top_bar (ADW_TOOLBAR_VIEW (toolbar), GTK_WIDGET (view->header));
  gtk_widget_set_margin_start (view->pages, 12);
  gtk_widget_set_margin_end (view->pages, 12);
  gtk_widget_set_margin_top (view->pages, 12);
  gtk_widget_set_margin_bottom (view->pages, 12);
  adw_toolbar_view_set_content (ADW_TOOLBAR_VIEW (toolbar), view->pages);
  adw_window_set_content (ADW_WINDOW (window), toolbar);

  view->cancel = gtk_button_new_with_label (_ ("Cancel"));
  view->review = gtk_button_new_with_label (_ ("Review Downloads"));
  view->help = gtk_button_new_from_icon_name ("help-browser-symbolic");
  gtk_widget_set_tooltip_text (view->help, _ ("Help"));
  gtk_accessible_update_property (GTK_ACCESSIBLE (view->help), GTK_ACCESSIBLE_PROPERTY_LABEL, _ ("Help"), -1);
  gtk_widget_add_css_class (view->review, "suggested-action");
  gtk_widget_set_sensitive (view->review, FALSE);
  gtk_widget_set_tooltip_text (view->review, _ ("Review the selection before downloading"));
  adw_header_bar_pack_start (view->header, view->cancel);
  adw_header_bar_pack_end (view->header, view->review);
  adw_header_bar_pack_end (view->header, view->help);
  gtk_window_set_default_widget (window, view->review);
  g_signal_connect_object (view->help, "clicked", G_CALLBACK (show_help), window, 0);
  g_signal_connect_object (view->cancel, "clicked", G_CALLBACK (gtk_window_close), window, G_CONNECT_SWAPPED);
  g_signal_connect_object (view->review, "clicked", G_CALLBACK (review_clicked), window, 0);
  g_signal_connect (window, "close-request", G_CALLBACK (close_requested), NULL);
  GtkEventController *keys = gtk_event_controller_key_new ();
  g_signal_connect_object (keys, "key-pressed", G_CALLBACK (key_pressed), window, 0);
  gtk_widget_add_controller (GTK_WIDGET (window), keys);
  mesh_gui_restore_window_geometry (window, settings, geometry_key (type));
  return window;
}

void
mesh_download_content_dialog_choose (GtkWindow *window, GAsyncReadyCallback callback, gpointer data)
{
  ContentDialog *view = view_of (window);
  g_return_if_fail (!view->completion);
  view->completion = g_task_new (NULL, NULL, callback, data);
  if (gtk_widget_get_visible (view->review))
    mesh_page_container_select (view->pages, mesh_content_provider_id (MESH_CONTENT_MODRINTH));
  gtk_window_present (window);
}

GPtrArray *
mesh_download_content_dialog_finish (GAsyncResult *result, GError **error)
{
  return g_task_propagate_pointer (G_TASK (result), error);
}
