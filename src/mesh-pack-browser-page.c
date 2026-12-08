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

#include <glib/gstdio.h>

#include "mesh-desktop-services.h"
#include "mesh-dialogs.h"
#include "mesh-instance-import-task.h"
#include "mesh-json-format.h"
#include "mesh-pack-browser-page.h"
#include "mesh-ui.h"

typedef struct
{
  GtkWindow *dialog;
  MeshContentProviderModel *model;
  MeshContentProvider provider;
  GtkSingleSelection *selection;
  GtkSearchEntry *term;
  GtkDropDown *sort, *versions;
  GtkWidget *description, *progress;
  MeshContentProject *project;
  gulong icon_handler;
  const GPtrArray *loaded;
  const gchar *body;
  const gchar *context;
  gchar *icon_file;
  GdkTexture *current_icon;
  gboolean open, setting_versions;
} Browser;

static Browser *
view_for (GtkWidget *page)
{
  return g_object_get_data (G_OBJECT (page), "mesh-pack-browser");
}

static void
free_view (gpointer data)
{
  Browser *view = data;
  if (view->dialog)
    g_object_remove_weak_pointer (G_OBJECT (view->dialog), (gpointer *) &view->dialog);
  if (view->icon_file)
    g_unlink (view->icon_file);
  g_free (view->icon_file);
  g_clear_object (&view->current_icon);
  if (view->project && g_signal_handler_is_connected (view->project, view->icon_handler))
    g_signal_handler_disconnect (view->project, view->icon_handler);
  g_clear_object (&view->project);
  g_object_unref (view->model);
  g_free (view);
}

static void
suggest_icon (Browser *view, MeshContentProject *project)
{
  GdkTexture *texture = mesh_content_project_icon (project);
  if (texture != view->current_icon)
    {
      g_set_object (&view->current_icon, texture);
      if (view->icon_file)
        {
          mesh_new_instance_dialog_suggest_icon (view->dialog, "default");
          g_unlink (view->icon_file);
        }
      g_clear_pointer (&view->icon_file, g_free);
      if (texture)
        {
          gint descriptor = g_file_open_tmp ("mesh-pack-icon-XXXXXX.png", &view->icon_file, NULL);
          if (descriptor >= 0)
            {
              g_close (descriptor, NULL);
              if (!gdk_texture_save_to_png (texture, view->icon_file))
                {
                  g_unlink (view->icon_file);
                  g_clear_pointer (&view->icon_file, g_free);
                }
            }
        }
    }
  if (view->icon_file)
    {
      const MeshContentProjectInfo *info = mesh_content_project_info (project);
      g_autofree gchar *key = g_strconcat (mesh_content_provider_id (view->provider), "-", info->id, NULL);
      mesh_new_instance_dialog_suggest_icon_file (view->dialog, view->icon_file, key);
    }
}

static void
selected_icon_changed (MeshContentProject *project, GtkWidget *page)
{
  Browser *view = view_for (page);
  if (view->open && view->dialog && gtk_single_selection_get_selected_item (view->selection) == project)
    suggest_icon (view, project);
}

static void
suggest (Browser *view)
{
  if (!view->open || !view->dialog)
    return;
  MeshContentProject *project = gtk_single_selection_get_selected_item (view->selection);
  const GPtrArray *versions = project ? mesh_content_project_versions (project) : NULL;
  guint position = gtk_drop_down_get_selected (view->versions);
  if (!versions || position >= versions->len)
    {
      mesh_new_instance_dialog_suggest (view->dialog, project ? mesh_content_project_info (project)->name : NULL, NULL);
      return;
    }
  MeshDownloadItem *item = versions->pdata[position];
  const MeshContentProjectInfo *info = mesh_content_project_info (project);
  MeshModOrigin *origin = item->origin;
  if (!origin->download_url || !*origin->download_url)
    {
      mesh_new_instance_dialog_suggest (view->dialog, info->name, NULL);
      return;
    }
  const gchar *label = origin->version_number && *origin->version_number ? origin->version_number : origin->filename;
  const MeshInstanceImportOptions options = {
    .source = origin->download_url,
    .provider = mesh_content_provider_id (view->provider),
    .pack_id = info->id,
    .pack_slug = info->slug,
    .pack_name = info->name,
    .version_id = origin->version_id,
    .version_label = label,
    .icon_url = info->icon,
    .trusted_source = TRUE,
    .manual_downloads = g_get_user_special_dir (G_USER_DIRECTORY_DOWNLOAD),
  };
  g_autoptr (MeshInstanceTask) task = mesh_instance_import_task_new (&options);
  g_autofree gchar *name = view->provider == MESH_CONTENT_MODRINTH ? g_strconcat (info->name, " ", label, NULL) : NULL;
  mesh_new_instance_dialog_suggest (view->dialog, name ? name : info->name, task);
  suggest_icon (view, project);
}

static void
set_description (Browser *view, MeshContentProject *project)
{
  if (!project)
    {
      mesh_project_description_page_set_html (view->description, "", NULL);
      return;
    }
  const MeshContentProjectInfo *info = mesh_content_project_info (project);
  const gchar *body = mesh_content_project_body (project);
  g_autofree gchar *name = g_markup_escape_text (info->name, -1);
  g_autofree gchar *site = info->website ? g_markup_escape_text (info->website, -1) : NULL;
  g_autofree gchar *title = site && *site ? g_strdup_printf ("<a href=\"%s\">%s</a>", site, name) : g_strdup (name);
  g_autofree gchar *authors = info->authors && *info->authors ? g_markup_escape_text (info->authors, -1) : NULL;
  g_autofree gchar *by = authors ? g_strconcat ("<br>", g_dpgettext2 (GETTEXT_PACKAGE, view->context, " by "), authors, NULL) : NULL;
  g_autofree gchar *summary = info->description ? g_markup_escape_text (info->description, -1) : NULL;
  g_autofree gchar *html = g_strconcat (title, by ? by : "", "<br><br>", body && *body ? body : summary ? summary
                                                                                                        : "",
                                        NULL);
  mesh_project_description_page_set_html (view->description, html, info->website);
}

static void
changed (MeshContentProviderModel *model, GtkWidget *page)
{
  Browser *view = view_for (page);
  gboolean busy = mesh_content_provider_model_loading (model);
  gtk_spinner_set_spinning (GTK_SPINNER (view->progress), busy);
  gtk_widget_set_visible (view->progress, busy);
  MeshContentProject *project = gtk_single_selection_get_selected_item (view->selection);
  const GPtrArray *versions = project ? mesh_content_project_versions (project) : NULL;
  const gchar *body = project ? mesh_content_project_body (project) : NULL;
  if (project != view->project || body != view->body)
    set_description (view, project);
  if (project != view->project || versions != view->loaded)
    {
      g_autoptr (GtkStringList) labels = gtk_string_list_new (NULL);
      guint preferred = GTK_INVALID_LIST_POSITION;
      for (guint i = 0; versions && i < versions->len; ++i)
        {
          const MeshDownloadItem *item = versions->pdata[i];
          const gchar *label = item->origin->version_number && *item->origin->version_number ? item->origin->version_number : item->origin->filename;
          const gchar *type = item->version_type;
          g_autofree gchar *marked = NULL;
          if (view->provider == MESH_CONTENT_MODRINTH)
            {
              if (g_strcmp0 (type, "release") == 0 && preferred == GTK_INVALID_LIST_POSITION)
                preferred = i;
              else if (g_strcmp0 (type, "alpha") == 0 || g_strcmp0 (type, "beta") == 0)
                marked = mesh_format (g_dpgettext2 (GETTEXT_PACKAGE, view->context, g_str_equal (type, "alpha") ? "%1 (Alpha)" : "%1 (Beta)"), (const gchar *[]){ label, NULL });
              else if (g_strcmp0 (type, "release") != 0)
                marked = mesh_format (g_dpgettext2 (GETTEXT_PACKAGE, view->context, "%1 (?)"), (const gchar *[]){ label, NULL });
            }
          gtk_string_list_append (labels, marked ? marked : label);
        }
      view->setting_versions = TRUE;
      gtk_drop_down_set_model (view->versions, G_LIST_MODEL (labels));
      gtk_drop_down_set_selected (view->versions, preferred == GTK_INVALID_LIST_POSITION && versions && versions->len ? 0 : preferred);
      view->setting_versions = FALSE;
    }
  if (project != view->project)
    {
      if (view->project)
        g_signal_handler_disconnect (view->project, view->icon_handler);
      g_set_object (&view->project, project);
      if (project)
        view->icon_handler = g_signal_connect_object (project, "icon-changed", G_CALLBACK (selected_icon_changed), page, 0);
    }
  view->loaded = versions;
  view->body = body;
  suggest (view);
}

static void
project_changed (GtkSingleSelection *selection, GParamSpec *property, GtkWidget *page)
{
  (void) property;
  Browser *view = view_for (page);
  MeshContentProject *project = gtk_single_selection_get_selected_item (selection);
  if (project)
    mesh_content_provider_model_load_entry (view->model, project);
  changed (view->model, page);
}

static void
version_changed (GtkDropDown *selector, GParamSpec *property, Browser *view)
{
  (void) selector;
  (void) property;
  if (!view->setting_versions)
    suggest (view);
}

static void
search (GtkWidget *page)
{
  Browser *view = view_for (page);
  if (!view->open)
    return;
  const MeshContentSearch query = {
    .term = gtk_editable_get_text (GTK_EDITABLE (view->term)),
    .sort = gtk_drop_down_get_selected (view->sort),
  };
  mesh_content_provider_model_search (view->model, &query);
}

static void
search_triggered (GtkWidget *control, GtkWidget *page)
{
  (void) control;
  search (page);
}

static void
sort_changed (GtkDropDown *sort, GParamSpec *property, GtkWidget *page)
{
  (void) sort;
  (void) property;
  search (page);
}

static void
search_failed (MeshContentProviderModel *model, GError *error, GtkWidget *page)
{
  (void) model;
  Browser *view = view_for (page);
  if (!view->open)
    return;
  g_autofree gchar *safe = g_markup_escape_text (error->message, -1);
  mesh_project_description_page_set_html (view->description, safe, NULL);
}

static void
edge_reached (GtkScrolledWindow *scroll, GtkPositionType edge, Browser *view)
{
  (void) scroll;
  if (view->open && edge == GTK_POS_BOTTOM)
    mesh_content_provider_model_fetch_more (view->model);
}

static void
opened (GtkWidget *page)
{
  Browser *view = view_for (page);
  view->open = TRUE;
  suggest (view);
  search (page);
}

static gboolean
balance_panes (GtkWidget *widget, GdkFrameClock *clock, gpointer data)
{
  (void) clock;
  (void) data;
  GtkOrientation orientation = gtk_orientable_get_orientation (GTK_ORIENTABLE (widget));
  gint size = orientation == GTK_ORIENTATION_HORIZONTAL ? gtk_widget_get_width (widget) : gtk_widget_get_height (widget);
  if (!size)
    return G_SOURCE_CONTINUE;
  gtk_paned_set_position (GTK_PANED (widget), size / 2);
  return G_SOURCE_REMOVE;
}

static GtkWidget *
pack_panes_new (void)
{
  GtkWidget *paned = gtk_paned_new (GTK_ORIENTATION_HORIZONTAL);
  gtk_paned_set_resize_start_child (GTK_PANED (paned), TRUE);
  gtk_paned_set_resize_end_child (GTK_PANED (paned), TRUE);
  gtk_widget_add_tick_callback (paned, balance_panes, NULL, NULL);
  return paned;
}

static void
closed (GtkWidget *page)
{
  view_for (page)->open = FALSE;
}

static GtkSearchEntry *
pack_search_entry_new (void)
{
  GtkSearchEntry *entry = GTK_SEARCH_ENTRY (gtk_search_entry_new ());
  const gchar *label = _ ("Search Modpacks");
  gtk_search_entry_set_placeholder_text (entry, label);
  gtk_accessible_update_property (GTK_ACCESSIBLE (entry), GTK_ACCESSIBLE_PROPERTY_LABEL, label, -1);
  gtk_widget_set_hexpand (GTK_WIDGET (entry), TRUE);
  return entry;
}

MeshPageSpec
mesh_pack_browser_page_new (GtkWindow *dialog, SoupSession *session, MeshHttpCache *cache, MeshContentProvider provider, const gchar *id, const gchar *title, const gchar *help, const gchar *context, const gchar *const *sorts)
{
  GtkWidget *page = gtk_box_new (GTK_ORIENTATION_VERTICAL, 8);
  Browser *view = g_new0 (Browser, 1);
  view->dialog = dialog;
  g_object_add_weak_pointer (G_OBJECT (dialog), (gpointer *) &view->dialog);
  view->provider = provider;
  view->context = context;
  view->model = mesh_content_provider_model_new_packs (session, provider);
  g_object_set_data_full (G_OBJECT (page), "mesh-pack-browser", view, free_view);
  GtkWidget *header = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 6);
  view->term = pack_search_entry_new ();
  gtk_box_append (GTK_BOX (header), GTK_WIDGET (view->term));
  GtkWidget *search_button = gtk_button_new_with_label (g_dpgettext2 (GETTEXT_PACKAGE, context, "Search"));
  gtk_box_append (GTK_BOX (header), search_button);
  g_autoptr (GtkStringList) sort_model = gtk_string_list_new (NULL);
  for (guint i = 0; sorts[i]; ++i)
    gtk_string_list_append (sort_model, g_dpgettext2 (GETTEXT_PACKAGE, context, sorts[i]));
  view->sort = GTK_DROP_DOWN (gtk_drop_down_new (G_LIST_MODEL (g_steal_pointer (&sort_model)), NULL));
  gtk_accessible_update_property (GTK_ACCESSIBLE (view->sort), GTK_ACCESSIBLE_PROPERTY_LABEL, _ ("Sort By"), -1);
  gtk_box_append (GTK_BOX (header), GTK_WIDGET (view->sort));
  gtk_box_append (GTK_BOX (page), header);
  view->progress = gtk_spinner_new ();
  gtk_widget_set_visible (view->progress, FALSE);
  gtk_box_append (GTK_BOX (page), view->progress);

  GtkWidget *paned = pack_panes_new ();
  GtkWidget *scroll = gtk_scrolled_window_new ();
  gtk_scrolled_window_set_policy (GTK_SCROLLED_WINDOW (scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
  gtk_scrolled_window_set_min_content_width (GTK_SCROLLED_WINDOW (scroll), 144);
  view->selection = gtk_single_selection_new (g_object_ref (mesh_content_provider_model_items (view->model)));
  gtk_single_selection_set_autoselect (view->selection, FALSE);
  gtk_single_selection_set_can_unselect (view->selection, TRUE);
  GtkWidget *list = gtk_list_view_new (GTK_SELECTION_MODEL (view->selection), mesh_project_item_delegate_new (view->model, NULL, "screenshot-placeholder", NULL, NULL));
  gtk_accessible_update_property (GTK_ACCESSIBLE (list), GTK_ACCESSIBLE_PROPERTY_LABEL, _ ("Search Results"), -1);
  gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (scroll), list);
  gtk_paned_set_start_child (GTK_PANED (paned), scroll);
  view->description = mesh_project_description_page_new (session, cache);
  mesh_project_description_page_set_cache_bucket (view->description, id);
  gtk_paned_set_end_child (GTK_PANED (paned), view->description);
  gtk_box_append (GTK_BOX (page), mesh_gui_adaptive_panes (GTK_PANED (paned)));

  GtkWidget *row = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 6);
  GtkWidget *label = gtk_label_new (g_dpgettext2 (GETTEXT_PACKAGE, context, "Version selected:"));
  gtk_box_append (GTK_BOX (row), label);
  view->versions = GTK_DROP_DOWN (gtk_drop_down_new (NULL, NULL));
  gtk_widget_set_hexpand (GTK_WIDGET (view->versions), TRUE);
  gtk_accessible_update_relation (GTK_ACCESSIBLE (view->versions), GTK_ACCESSIBLE_RELATION_LABELLED_BY, label, NULL, -1);
  gtk_box_append (GTK_BOX (row), GTK_WIDGET (view->versions));
  gtk_box_append (GTK_BOX (page), row);

  g_signal_connect_object (view->model, "changed", G_CALLBACK (changed), page, 0);
  g_signal_connect_object (view->model, "request-failed", G_CALLBACK (search_failed), page, 0);
  g_signal_connect_object (view->selection, "notify::selected-item", G_CALLBACK (project_changed), page, 0);
  g_signal_connect_object (view->term, "activate", G_CALLBACK (search_triggered), page, 0);
  g_signal_connect_object (search_button, "clicked", G_CALLBACK (search_triggered), page, 0);
  g_signal_connect_object (view->sort, "notify::selected", G_CALLBACK (sort_changed), page, 0);
  g_signal_connect (scroll, "edge-reached", G_CALLBACK (edge_reached), view);
  g_signal_connect (view->versions, "notify::selected", G_CALLBACK (version_changed), view);
  return (MeshPageSpec){ .id = id, .title = g_dpgettext2 (GETTEXT_PACKAGE, context, title), .help = help, .content = page, .opened = opened, .closed = closed };
}

MeshPackCatalogControls
mesh_pack_catalog_controls_new (GListModel *items, SoupSession *session, MeshHttpCache *cache, const gchar *context, const gchar *bucket, gboolean search, gboolean versions)
{
  MeshPackCatalogControls controls = { 0 };
  controls.widget = gtk_box_new (GTK_ORIENTATION_VERTICAL, 8);
  controls.header = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 6);
  gtk_box_append (GTK_BOX (controls.widget), controls.header);
  if (search)
    {
      controls.search = pack_search_entry_new ();
      gtk_box_append (GTK_BOX (controls.header), GTK_WIDGET (controls.search));
      controls.search_button = gtk_button_new_with_label (g_dpgettext2 (GETTEXT_PACKAGE, context, "Search"));
      gtk_box_append (GTK_BOX (controls.header), controls.search_button);
    }
  controls.busy = GTK_SPINNER (gtk_spinner_new ());
  gtk_widget_set_visible (GTK_WIDGET (controls.busy), FALSE);
  gtk_box_append (GTK_BOX (controls.widget), GTK_WIDGET (controls.busy));

  GtkWidget *paned = pack_panes_new ();
  controls.scroll = gtk_scrolled_window_new ();
  gtk_scrolled_window_set_policy (GTK_SCROLLED_WINDOW (controls.scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
  gtk_scrolled_window_set_min_content_width (GTK_SCROLLED_WINDOW (controls.scroll), 144);
  controls.selection = gtk_single_selection_new (g_object_ref (items));
  gtk_single_selection_set_autoselect (controls.selection, FALSE);
  gtk_single_selection_set_can_unselect (controls.selection, TRUE);
  gtk_single_selection_set_selected (controls.selection, GTK_INVALID_LIST_POSITION);
  const gchar *fallback = g_strcmp0 (bucket, "ATLauncherPacks") == 0 ? "atlauncher-placeholder" : "screenshot-placeholder";
  GtkWidget *list = gtk_list_view_new (GTK_SELECTION_MODEL (controls.selection), mesh_project_item_delegate_new (NULL, session, fallback, NULL, NULL));
  gtk_accessible_update_property (GTK_ACCESSIBLE (list), GTK_ACCESSIBLE_PROPERTY_LABEL, _ ("Modpacks"), -1);
  gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (controls.scroll), list);
  gtk_paned_set_start_child (GTK_PANED (paned), controls.scroll);
  controls.details = mesh_project_description_page_new (session, cache);
  mesh_project_description_page_set_cache_bucket (controls.details, bucket);
  gtk_paned_set_end_child (GTK_PANED (paned), controls.details);
  gtk_box_append (GTK_BOX (controls.widget), mesh_gui_adaptive_panes (GTK_PANED (paned)));

  if (versions)
    {
      GtkWidget *row = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 6);
      GtkWidget *label = gtk_label_new (g_dpgettext2 (GETTEXT_PACKAGE, context, "Version selected:"));
      gtk_box_append (GTK_BOX (row), label);
      controls.versions = GTK_DROP_DOWN (gtk_drop_down_new (NULL, NULL));
      gtk_widget_set_hexpand (GTK_WIDGET (controls.versions), TRUE);
      gtk_accessible_update_relation (GTK_ACCESSIBLE (controls.versions), GTK_ACCESSIBLE_RELATION_LABELLED_BY, label, NULL, -1);
      gtk_box_append (GTK_BOX (row), GTK_WIDGET (controls.versions));
      gtk_box_append (GTK_BOX (controls.widget), row);
    }
  return controls;
}

void
mesh_pack_catalog_message (const MeshPackCatalogControls *controls, const gchar *plain)
{
  g_auto (GStrv) lines = g_strsplit (plain ? plain : "", "\n", -1);
  g_autoptr (GString) html = g_string_new (NULL);
  for (guint i = 0; lines[i]; ++i)
    {
      g_autofree gchar *escaped = g_markup_escape_text (lines[i], -1);
      if (i)
        g_string_append (html, "<br>");
      g_string_append (html, escaped);
    }
  mesh_project_description_page_set_html (controls->details, html->str, NULL);
}
