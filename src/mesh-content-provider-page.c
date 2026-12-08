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
#include "mesh-pages.h"
#include "mesh-ui.h"
#include "mesh-version-picker.h"

typedef struct
{
  GtkWindow *dialog;
  GtkWidget *page;
  MeshContentProviderModel *model;
  MeshModMetadataIndex *installed;
  MeshContentProvider provider;
  MeshContentType content_type;
  GtkWidget *search_bar, *list_panel, *description, *filters, *choose, *cancel;
  GtkWidget *filter_button, *filter_revealer, *load_indicator, *error;
  GtkWidget *results, *empty_results;
  GtkLabel *error_text;
  GtkSearchEntry *search;
  GtkDropDown *sort, *versions;
  GtkListView *list;
  GtkSingleSelection *selection;
  GArray *version_positions;
  GHashTable *pending;
  MeshContentProject *shown;
  const gchar *body_seen;
  const GPtrArray *versions_seen, *categories_seen;
  gchar *pending_slug;
  guint search_timer;
  gboolean opened, reinstall, direct, blocking, explicit_choice;
} ProviderPage;

static ProviderPage *
view_for (GtkWidget *page)
{
  return g_object_get_data (G_OBJECT (page), "mesh-content-provider-page");
}

static void
free_view (gpointer data)
{
  ProviderPage *view = data;
  if (view->dialog)
    g_object_remove_weak_pointer (G_OBJECT (view->dialog), (gpointer *) &view->dialog);
  if (view->search_timer)
    g_source_remove (view->search_timer);
  g_clear_object (&view->shown);
  g_clear_object (&view->installed);
  g_object_unref (view->model);
  g_array_unref (view->version_positions);
  g_hash_table_unref (view->pending);
  g_free (view->pending_slug);
  g_free (view);
}

static gint
version_index (ProviderPage *view)
{
  guint i = gtk_drop_down_get_selected (view->versions);
  return i < view->version_positions->len ? g_array_index (view->version_positions, gint, i) : -1;
}

static gboolean
allowed (ProviderPage *view, MeshDownloadItem *version)
{
  return mesh_content_filter_widget_allows_channel (view->filters, version->version_type);
}

static void
update_buttons (ProviderPage *view)
{
  const gchar *noun = _ (mesh_content_type_noun (view->content_type, FALSE));
  MeshContentProject *project = gtk_single_selection_get_selected_item (view->selection);
  gboolean queued = project && view->dialog &&
                    mesh_download_content_dialog_queued (view->dialog, mesh_content_project_info (project)->name);
  const GPtrArray *versions = project ? mesh_content_project_versions (project) : NULL;
  g_autofree gchar *label = NULL;
  const gchar *text;
  gboolean enabled = queued || version_index (view) >= 0;
  if (view->reinstall)
    {
      text = C_ ("ContentProviderPage|", "Reinstall");
      enabled = version_index (view) >= 0;
    }
  else if (project && !queued && !versions)
    text = C_ ("ContentProviderPage|", "Loading versions...");
  else if (project && !enabled)
    text = C_ ("ContentProviderPage|", "No Compatible Version");
  else
    {
      label = mesh_format (queued ? C_ ("ContentProviderPage|", "Deselect %1 for download") : C_ ("ContentProviderPage|", "Select %1 for download"), (const gchar *[]){ noun, NULL });
      text = label;
    }
  gtk_button_set_label (GTK_BUTTON (view->choose), text);
  gtk_widget_set_sensitive (view->choose, enabled);
}

static void
update_description (ProviderPage *view, MeshContentProject *project)
{
  if (!project)
    {
      mesh_project_description_page_set_html (view->description, "", NULL);
      return;
    }
  const MeshContentProjectInfo *info = mesh_content_project_info (project);
  const gchar *body = mesh_content_project_body (project);
  g_autofree gchar *title = g_markup_escape_text (info->name, -1);
  g_autofree gchar *url = info->website ? g_markup_escape_text (info->website, -1) : NULL;
  g_autoptr (GString) html = g_string_new (NULL);
  if (url && *url)
    g_string_append_printf (html, "<a href=\"%s\">%s</a>", url, title);
  else
    g_string_append (html, title);
  if (info->authors && *info->authors)
    {
      g_autofree gchar *by = mesh_format (C_ ("ContentProviderPage|", "by %1"), (const gchar *[]){ info->authors, NULL });
      g_autofree gchar *escaped = g_markup_escape_text (by, -1);
      g_string_append_printf (html, "<br>%s", escaped);
    }
  g_string_append (html, "<hr>");
  g_autofree gchar *summary = info->description ? g_markup_escape_text (info->description, -1) : NULL;
  g_string_append (html, body && *body ? body : summary ? summary
                                                        : "");
  mesh_project_description_page_set_html (view->description, html->str, info->website);
}

static void
update_versions (ProviderPage *view, MeshContentProject *project)
{
  gint old = version_index (view);
  const GPtrArray *versions = project ? mesh_content_project_versions (project) : NULL;
  g_autoptr (GtkStringList) labels = gtk_string_list_new (NULL);
  g_array_set_size (view->version_positions, 0);
  guint selected = 0;
  if (versions && view->dialog)
    {
      const MeshContentProjectInfo *info = mesh_content_project_info (project);
      g_autofree gchar *installed = mesh_download_content_dialog_installed_version (view->dialog,
                                                                                    mesh_content_provider_id (view->provider), info->id);
      for (guint i = 0; i < versions->len; ++i)
        {
          MeshDownloadItem *item = versions->pdata[i];
          if (!allowed (view, item))
            continue;
          const MeshModOrigin *origin = item->origin;
          const gchar *name = origin->version_number && *origin->version_number ? origin->version_number : origin->filename;
          gboolean is_installed = installed && *installed && g_strcmp0 (installed, origin->version_id) == 0;
          g_autofree gchar *channel = item->version_type && *item->version_type ? g_strdup_printf (" [%s]", item->version_type) : NULL;
          g_autofree gchar *text = g_strconcat (name, channel ? channel : "", is_installed ? C_ ("ContentProviderPage|", " [installed]") : "", NULL);
          gtk_string_list_append (labels, text);
          if (project == view->shown && old == (gint) i)
            selected = view->version_positions->len;
          gint position = i;
          g_array_append_val (view->version_positions, position);
        }
    }
  if (!view->version_positions->len)
    gtk_string_list_append (labels, C_ ("ContentProviderPage|", "No valid version found."));
  gtk_drop_down_set_model (view->versions, G_LIST_MODEL (labels));
  gtk_drop_down_set_selected (view->versions, selected);
  gtk_widget_set_sensitive (GTK_WIDGET (view->versions), view->version_positions->len > 0);
  update_buttons (view);
}

static void
update_project (ProviderPage *view, gboolean force_versions)
{
  MeshContentProject *project = gtk_single_selection_get_selected_item (view->selection);
  const gchar *body = project ? mesh_content_project_body (project) : NULL;
  const GPtrArray *versions = project ? mesh_content_project_versions (project) : NULL;
  if (project != view->shown || view->body_seen != body)
    update_description (view, project);
  if (project != view->shown || view->versions_seen != versions || force_versions)
    update_versions (view, project);
  g_set_object (&view->shown, project);
  view->body_seen = body;
  view->versions_seen = versions;
  update_buttons (view);
}

static void
selection_changed (GtkSingleSelection *selection, GParamSpec *property, ProviderPage *view)
{
  (void) property;
  MeshContentProject *project = gtk_single_selection_get_selected_item (selection);
  if (project)
    mesh_content_provider_model_load_entry (view->model, project);
  update_project (view, FALSE);
}

static void
version_changed (GtkDropDown *drop_down, GParamSpec *property, ProviderPage *view)
{
  (void) drop_down;
  (void) property;
  update_buttons (view);
}

static void
no_versions (ProviderPage *view, MeshContentProject *project, gboolean unavailable)
{
  if (!view->opened || !view->dialog || !gtk_widget_get_root (view->description))
    return;
  const gchar *message = unavailable ? "No versions of '%1' are available for this instance.\nThe author may have blocked third-party launchers, or there may be no build for this Minecraft version." : "Every version of '%1' is on a release channel that the filter is currently hiding.";
  g_autofree gchar *detail = mesh_format (g_dpgettext2 (GETTEXT_PACKAGE, "ContentProviderPage|", message), (const gchar *[]){ mesh_content_project_info (project)->name, NULL });
  mesh_custom_message_box_show (view->description, C_ ("ContentProviderPage|", "No versions available"), detail);
}

static void
toggle_project (MeshContentProject *project, gboolean checked, gpointer data)
{
  ProviderPage *view = data;
  if (!view->dialog || !project)
    return;
  const gchar *name = mesh_content_project_info (project)->name;
  if (mesh_download_content_dialog_queued (view->dialog, name) && !view->reinstall)
    {
      mesh_download_content_dialog_unqueue (view->dialog, name);
      return;
    }
  const GPtrArray *versions = mesh_content_project_versions (project);
  if (!versions)
    {
      if (checked)
        g_hash_table_add (view->pending, g_object_ref (project));
      mesh_content_provider_model_load_entry (view->model, project);
      return;
    }
  gint picked = project == gtk_single_selection_get_selected_item (view->selection) ? version_index (view) : -1;
  if (picked < 0)
    for (guint i = 0; i < versions->len; ++i)
      if (allowed (view, versions->pdata[i]))
        {
          picked = i;
          break;
        }
  if (picked < 0)
    {
      no_versions (view, project, !versions->len);
      return;
    }
  mesh_download_content_dialog_queue (view->dialog, versions->pdata[picked]);
  if (view->reinstall)
    mesh_download_content_dialog_accept (view->dialog);
}

static void
select_clicked (GtkButton *button, ProviderPage *view)
{
  (void) button;
  toggle_project (gtk_single_selection_get_selected_item (view->selection), TRUE, view);
}

static void
activated (GtkListView *list, guint position, ProviderPage *view)
{
  (void) list;
  g_autoptr (MeshContentProject) project = g_list_model_get_item (mesh_content_provider_model_items (view->model), position);
  toggle_project (project, TRUE, view);
}

static void
maybe_select_slug (ProviderPage *view)
{
  if (!view->pending_slug && !view->direct)
    return;
  GListModel *projects = mesh_content_provider_model_items (view->model);
  guint count = g_list_model_get_n_items (projects);
  guint position = GTK_INVALID_LIST_POSITION;
  if (view->direct)
    {
      view->direct = FALSE;
      if (count)
        position = 0;
      else
        {
          gtk_label_set_text (view->error_text, C_ ("ContentProviderPage|", "The resource was not found"));
          gtk_widget_set_visible (view->error, TRUE);
        }
    }
  else
    {
      for (guint i = 0; i < count; ++i)
        {
          g_autoptr (MeshContentProject) project = g_list_model_get_item (projects, i);
          const MeshContentProjectInfo *info = mesh_content_project_info (project);
          if (info->slug && g_ascii_strcasecmp (info->slug, view->pending_slug) == 0)
            {
              position = i;
              break;
            }
        }
      g_clear_pointer (&view->pending_slug, g_free);
    }
  if (position != GTK_INVALID_LIST_POSITION)
    {
      gtk_single_selection_set_selected (view->selection, position);
      if (!view->reinstall)
        gtk_list_view_scroll_to (view->list, position, GTK_LIST_SCROLL_NONE, NULL);
    }
}

static void
model_changed (MeshContentProviderModel *model, GtkWidget *page)
{
  ProviderPage *view = view_for (page);
  gboolean loading = mesh_content_provider_model_loading (model);
  gtk_widget_set_visible (view->load_indicator, loading);
  gtk_spinner_set_spinning (GTK_SPINNER (view->load_indicator), loading);
  gboolean empty = view->opened && !loading && !gtk_widget_get_visible (view->error) &&
                   g_list_model_get_n_items (mesh_content_provider_model_items (model)) == 0;
  gtk_stack_set_visible_child (GTK_STACK (view->list_panel), empty ? view->empty_results : view->results);
  const GPtrArray *categories = mesh_content_provider_model_categories (model);
  if (categories && categories != view->categories_seen)
    {
      view->categories_seen = categories;
      mesh_content_filter_widget_set_categories (view->filters, (GPtrArray *) categories);
    }
  if (view->blocking)
    return;
  if (!loading)
    maybe_select_slug (view);
  update_project (view, FALSE);
  g_autoptr (GPtrArray) ready = g_ptr_array_new_with_free_func (g_object_unref);
  GHashTableIter iter;
  gpointer project;
  g_hash_table_iter_init (&iter, view->pending);
  while (g_hash_table_iter_next (&iter, &project, NULL))
    if (mesh_content_project_versions (project))
      {
        g_ptr_array_add (ready, g_object_ref (project));
        g_hash_table_iter_remove (&iter);
      }
  for (guint i = 0; i < ready->len; ++i)
    toggle_project (ready->pdata[i], TRUE, view);
}

static void
request_failed (MeshContentProviderModel *model, GError *error, GtkWidget *page)
{
  (void) model;
  ProviderPage *view = view_for (page);
  if (view->opened && !view->direct)
    {
      gtk_label_set_text (view->error_text, error->message);
      gtk_widget_set_visible (view->error, TRUE);
    }
}

static void
stop_timer (ProviderPage *view)
{
  if (view->search_timer)
    g_clear_handle_id (&view->search_timer, g_source_remove);
}

static void
search_with (ProviderPage *view, const gchar *term)
{
  g_hash_table_remove_all (view->pending);
  gtk_widget_set_visible (view->error, FALSE);
  const MeshContentSearch query = {
    .type = view->content_type,
    .term = term,
    .filters = mesh_content_filter_widget_search (view->filters),
    .sort = gtk_drop_down_get_selected (view->sort),
  };
  view->blocking = TRUE;
  mesh_content_provider_model_search (view->model, &query);
  view->blocking = FALSE;
  model_changed (view->model, view->page);
}

static void
trigger_search (ProviderPage *view)
{
  stop_timer (view);
  if (!view->opened || view->reinstall)
    return;
  g_autofree gchar *term = g_strstrip (g_strdup (gtk_editable_get_text (GTK_EDITABLE (view->search))));
  if (view->dialog && (strstr (term, "://") || strstr (term, ".com/")))
    {
      g_autofree gchar *uri = strstr (term, "://") ? NULL : g_strconcat ("https://", term, NULL);
      if (mesh_download_content_dialog_open_link (view->dialog, uri ? uri : term))
        return;
    }
  g_clear_pointer (&view->pending_slug, g_free);
  search_with (view, term);
}

static gboolean
search_later (gpointer data)
{
  ProviderPage *view = data;
  view->search_timer = 0;
  trigger_search (view);
  return G_SOURCE_REMOVE;
}

static void
search_changed (GtkEditable *search, ProviderPage *view)
{
  (void) search;
  if (!view->opened || view->explicit_choice)
    return;
  stop_timer (view);
  view->search_timer = g_timeout_add (300, search_later, view);
}

static void
search_activated (GtkSearchEntry *search, ProviderPage *view)
{
  (void) search;
  trigger_search (view);
}

static void
sort_changed (GtkDropDown *sort, GParamSpec *property, ProviderPage *view)
{
  (void) sort;
  (void) property;
  trigger_search (view);
}

static void
filter_changed (GtkWidget *filters, gboolean search, gpointer data)
{
  ProviderPage *view = data;
  if (search)
    trigger_search (view);
  else
    {
      mesh_content_provider_model_set_installed (view->model, view->installed,
                                                 !view->reinstall && mesh_content_filter_widget_hides_installed (filters));
      update_project (view, TRUE);
    }
}

static void
reached_edge (GtkScrolledWindow *scroll, GtkPositionType position, ProviderPage *view)
{
  (void) scroll;
  if (position == GTK_POS_BOTTOM && view->opened && !view->reinstall)
    mesh_content_provider_model_fetch_more (view->model);
}

static void
link_opened (GtkWidget *widget, const gchar *url, gpointer data)
{
  (void) widget;
  ProviderPage *view = data;
  if (!view->reinstall && view->dialog && mesh_download_content_dialog_open_link (view->dialog, url))
    return;
  const gchar *scheme = g_uri_peek_scheme (url);
  if (g_strcmp0 (scheme, "https") == 0 || g_strcmp0 (scheme, "http") == 0)
    mesh_desktop_open_uri (url, NULL);
}

static const gchar *
search_term (GtkWidget *page)
{
  return gtk_editable_get_text (GTK_EDITABLE (view_for (page)->search));
}

static void
set_search_term (GtkWidget *page, const gchar *term)
{
  ProviderPage *view = view_for (page);
  view->explicit_choice = TRUE;
  gtk_editable_set_text (GTK_EDITABLE (view->search), term ? term : "");
  view->explicit_choice = FALSE;
}

static void
set_selected (GtkWidget *page, const gchar *const *names)
{
  mesh_content_provider_model_set_selected (view_for (page)->model, names);
}

static void
set_installed (GtkWidget *page, MeshModMetadataIndex *installed)
{
  ProviderPage *view = view_for (page);
  g_set_object (&view->installed, installed);
  mesh_content_provider_model_set_installed (view->model, installed,
                                             !view->reinstall && mesh_content_filter_widget_hides_installed (view->filters));
  update_project (view, TRUE);
}

static void
open_project (GtkWidget *page, const gchar *id, gboolean reinstall)
{
  ProviderPage *view = view_for (page);
  stop_timer (view);
  view->reinstall = reinstall;
  if (reinstall)
    {
      gtk_widget_set_visible (view->search_bar, FALSE);
      gtk_widget_set_visible (view->filter_revealer, FALSE);
      gtk_widget_set_visible (view->list_panel, FALSE);
      gtk_widget_set_visible (view->cancel, TRUE);
      mesh_content_provider_model_set_installed (view->model, view->installed, FALSE);
    }
  if (!reinstall && view->provider == MESH_CONTENT_CURSEFORGE && strspn (id, "0123456789") != strlen (id))
    {
      g_set_str (&view->pending_slug, id);
      set_search_term (page, id);
      search_with (view, id);
      return;
    }
  gtk_widget_set_visible (view->error, FALSE);
  g_hash_table_remove_all (view->pending);
  g_clear_pointer (&view->pending_slug, g_free);
  view->direct = TRUE;
  view->blocking = TRUE;
  MeshContentFilters filters = mesh_content_filter_widget_search (view->filters);
  mesh_content_provider_model_search_project_filtered (view->model, id, &filters);
  view->blocking = FALSE;
  model_changed (view->model, page);
}

static void
opened (GtkWidget *page)
{
  ProviderPage *view = view_for (page);
  view->opened = TRUE;
  if (!view->reinstall)
    {
      search_changed (NULL, view);
      gtk_widget_grab_focus (GTK_WIDGET (view->search));
    }
}

static void
closed (GtkWidget *page)
{
  ProviderPage *view = view_for (page);
  view->opened = FALSE;
  stop_timer (view);
}

static gboolean
keyboard_shortcuts (GtkEventControllerKey *keys, guint key, guint code, GdkModifierType mods, ProviderPage *view)
{
  (void) keys;
  (void) code;
  guint search_key;
  GdkModifierType search_mods;
  gtk_accelerator_parse ("<Primary>f", &search_key, &search_mods);
  if (key == search_key && (mods & gtk_accelerator_get_default_mod_mask ()) == search_mods &&
      gtk_widget_get_mapped (GTK_WIDGET (view->search)))
    return gtk_widget_grab_focus (GTK_WIDGET (view->search));
  if (!view->reinstall || !(mods & (GDK_CONTROL_MASK | GDK_META_MASK)) || (key != GDK_KEY_Return && key != GDK_KEY_KP_Enter))
    return FALSE;
  if (gtk_widget_get_sensitive (view->choose))
    select_clicked (NULL, view);
  return TRUE;
}

static MeshPageSpec
provider_page_new (GtkWindow *dialog, MeshContentProvider provider, MeshContentType type, const gchar *version, const gchar *loader, MeshMetaIndex *metadata, SoupSession *session, MeshHttpCache *cache)
{
  GtkWidget *page = gtk_box_new (GTK_ORIENTATION_VERTICAL, 8);
  ProviderPage *view = g_new0 (ProviderPage, 1);
  view->dialog = dialog;
  view->page = page;
  g_object_add_weak_pointer (G_OBJECT (dialog), (gpointer *) &view->dialog);
  view->provider = provider;
  view->content_type = type;
  view->model = mesh_content_provider_model_new (session, provider, type);
  view->pending = g_hash_table_new_full (g_direct_hash, g_direct_equal, g_object_unref, NULL);
  view->version_positions = g_array_new (FALSE, FALSE, sizeof (gint));
  g_object_set_data_full (G_OBJECT (page), "mesh-content-provider-page", view, free_view);

  view->search_bar = gtk_box_new (GTK_ORIENTATION_VERTICAL, 6);
  view->search = GTK_SEARCH_ENTRY (gtk_search_entry_new ());
  const gchar *noun = _ (mesh_content_type_noun (type, TRUE));
  g_autofree gchar *search_label = mesh_format (C_ ("ContentProviderPage|", "Search for %1"), (const gchar *[]){ noun, NULL });
  gtk_search_entry_set_placeholder_text (view->search, search_label);
  gtk_accessible_update_property (GTK_ACCESSIBLE (view->search), GTK_ACCESSIBLE_PROPERTY_LABEL, search_label, -1);
  gtk_box_append (GTK_BOX (view->search_bar), GTK_WIDGET (view->search));
  GtkWidget *options = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 6);
  gtk_widget_set_halign (options, GTK_ALIGN_END);
  g_autoptr (GtkStringList) sort_labels = gtk_string_list_new (NULL);
  gsize length;
  const MeshContentSort *sorts = mesh_content_provider_sorts (provider, &length);
  for (gsize i = 0; i < length; ++i)
    gtk_string_list_append (sort_labels, _ (sorts[i].label));
  view->sort = GTK_DROP_DOWN (gtk_drop_down_new (G_LIST_MODEL (g_steal_pointer (&sort_labels)), NULL));
  gtk_accessible_update_property (GTK_ACCESSIBLE (view->sort), GTK_ACCESSIBLE_PROPERTY_LABEL, _ ("Sort By"), -1);
  gtk_box_append (GTK_BOX (options), GTK_WIDGET (view->sort));
  view->filter_button = gtk_toggle_button_new_with_label (C_ ("ContentProviderPage|", "Filter options"));
  gtk_widget_set_visible (view->filter_button, mesh_content_type_uses_loader (type));
  gtk_box_append (GTK_BOX (options), view->filter_button);
  gtk_box_append (GTK_BOX (view->search_bar), options);
  gtk_box_append (GTK_BOX (page), view->search_bar);
  view->load_indicator = gtk_spinner_new ();
  gtk_widget_set_visible (view->load_indicator, FALSE);
  gtk_box_append (GTK_BOX (page), view->load_indicator);
  view->error = gtk_label_new (NULL);
  view->error_text = GTK_LABEL (view->error);
  gtk_label_set_wrap (view->error_text, TRUE);
  gtk_widget_set_visible (view->error, FALSE);
  gtk_box_append (GTK_BOX (page), view->error);

  view->filters = mesh_content_filter_widget_new (type, version, loader, mesh_content_provider_has_extended_filters (provider), metadata);
  view->filter_revealer = gtk_revealer_new ();
  GtkWidget *filter_scroll = gtk_scrolled_window_new ();
  gtk_scrolled_window_set_max_content_height (GTK_SCROLLED_WINDOW (filter_scroll), 230);
  gtk_scrolled_window_set_propagate_natural_height (GTK_SCROLLED_WINDOW (filter_scroll), TRUE);
  gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (filter_scroll), view->filters);
  gtk_revealer_set_child (GTK_REVEALER (view->filter_revealer), filter_scroll);
  g_object_bind_property (view->filter_button, "active", view->filter_revealer, "reveal-child", G_BINDING_SYNC_CREATE);
  gtk_accessible_update_relation (GTK_ACCESSIBLE (view->filter_button), GTK_ACCESSIBLE_RELATION_CONTROLS,
                                  view->filter_revealer, NULL, -1);
  gtk_box_append (GTK_BOX (page), view->filter_revealer);

  GtkWidget *paned = gtk_paned_new (GTK_ORIENTATION_HORIZONTAL);
  gtk_paned_set_position (GTK_PANED (paned), 290);
  gtk_box_append (GTK_BOX (page), mesh_gui_adaptive_panes (GTK_PANED (paned)));
  view->list_panel = gtk_stack_new ();
  gtk_widget_set_size_request (view->list_panel, 220, -1);
  view->results = gtk_scrolled_window_new ();
  gtk_scrolled_window_set_policy (GTK_SCROLLED_WINDOW (view->results), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
  view->selection = gtk_single_selection_new (g_object_ref (mesh_content_provider_model_items (view->model)));
  gtk_single_selection_set_autoselect (view->selection, FALSE);
  gtk_single_selection_set_can_unselect (view->selection, TRUE);
  GtkListItemFactory *factory = mesh_project_item_delegate_new (view->model, NULL, "centralmods", toggle_project, view);
  view->list = GTK_LIST_VIEW (gtk_list_view_new (GTK_SELECTION_MODEL (view->selection), factory));
  gtk_accessible_update_property (GTK_ACCESSIBLE (view->list), GTK_ACCESSIBLE_PROPERTY_LABEL, _ ("Search Results"), -1);
  gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (view->results), GTK_WIDGET (view->list));
  gtk_stack_add_child (GTK_STACK (view->list_panel), view->results);
  view->empty_results = adw_status_page_new ();
  gtk_widget_add_css_class (view->empty_results, "compact");
  adw_status_page_set_icon_name (ADW_STATUS_PAGE (view->empty_results), "system-search-symbolic");
  adw_status_page_set_title (ADW_STATUS_PAGE (view->empty_results), _ ("No Results"));
  adw_status_page_set_description (ADW_STATUS_PAGE (view->empty_results), _ ("Try a different search."));
  gtk_stack_add_child (GTK_STACK (view->list_panel), view->empty_results);
  gtk_stack_set_hhomogeneous (GTK_STACK (view->list_panel), FALSE);
  gtk_stack_set_vhomogeneous (GTK_STACK (view->list_panel), FALSE);
  gtk_paned_set_start_child (GTK_PANED (paned), view->list_panel);
  view->description = mesh_project_description_page_new (session, cache);
  gtk_widget_set_hexpand (view->description, TRUE);
  mesh_project_description_page_set_cache_bucket (view->description, mesh_content_provider_id (provider));
  mesh_project_description_page_set_link_handler (view->description, link_opened, view);
  gtk_paned_set_end_child (GTK_PANED (paned), view->description);

  GtkWidget *controls = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 6);
  GtkWidget *label = gtk_label_new (C_ ("ContentProviderPage|", "Version selected:"));
  gtk_box_append (GTK_BOX (controls), label);
  view->versions = GTK_DROP_DOWN (gtk_drop_down_new (NULL, NULL));
  gtk_widget_set_hexpand (GTK_WIDGET (view->versions), TRUE);
  gtk_accessible_update_relation (GTK_ACCESSIBLE (view->versions), GTK_ACCESSIBLE_RELATION_LABELLED_BY, label, NULL, -1);
  gtk_box_append (GTK_BOX (controls), GTK_WIDGET (view->versions));
  view->cancel = gtk_button_new_with_label (C_ ("ContentProviderPage|", "Cancel"));
  gtk_widget_set_visible (view->cancel, FALSE);
  gtk_box_append (GTK_BOX (controls), view->cancel);
  view->choose = gtk_button_new ();
  gtk_box_append (GTK_BOX (controls), view->choose);
  gtk_box_append (GTK_BOX (page), controls);

  g_signal_connect (view->search, "changed", G_CALLBACK (search_changed), view);
  g_signal_connect (view->search, "activate", G_CALLBACK (search_activated), view);
  g_signal_connect (view->sort, "notify::selected", G_CALLBACK (sort_changed), view);
  g_signal_connect (view->versions, "notify::selected", G_CALLBACK (version_changed), view);
  g_signal_connect (view->choose, "clicked", G_CALLBACK (select_clicked), view);
  g_signal_connect_object (view->cancel, "clicked", G_CALLBACK (gtk_window_close), dialog, G_CONNECT_SWAPPED);
  g_signal_connect (view->results, "edge-reached", G_CALLBACK (reached_edge), view);
  g_signal_connect (view->selection, "notify::selected-item", G_CALLBACK (selection_changed), view);
  g_signal_connect (view->list, "activate", G_CALLBACK (activated), view);
  g_signal_connect_object (view->model, "changed", G_CALLBACK (model_changed), page, 0);
  g_signal_connect_object (view->model, "request-failed", G_CALLBACK (request_failed), page, 0);
  mesh_content_filter_widget_set_changed (view->filters, filter_changed, view);
  GtkEventController *keys = gtk_event_controller_key_new ();
  gtk_event_controller_set_propagation_phase (keys, GTK_PHASE_CAPTURE);
  g_signal_connect (keys, "key-pressed", G_CALLBACK (keyboard_shortcuts), view);
  gtk_widget_add_controller (page, keys);
  update_versions (view, NULL);
  if (mesh_content_type_uses_loader (type))
    mesh_content_provider_model_load_categories (view->model);
  return (MeshPageSpec){
    .id = mesh_content_provider_id (provider),
    .title = mesh_content_provider_name (provider),
    .icon_name = provider == MESH_CONTENT_MODRINTH ? "modrinth" : "flame",
    .content = page,
    .opened = opened,
    .closed = closed,
  };
}

void
mesh_content_provider_pages_add (GtkWindow *dialog, MeshMinecraftInstance *instance, MeshContentType type, MeshMetaIndex *metadata, SoupSession *session, MeshHttpCache *cache)
{
  MeshPackProfile *profile = mesh_minecraft_instance_profile (instance);
  g_autoptr (MeshComponent) component = mesh_pack_profile_lookup (profile, "net.minecraft");
  const gchar *version = component ? mesh_component_version (component) : NULL;
  const gchar *loader = mesh_instance_mod_loader (profile);
  const MeshDownloadProviderActions actions = { search_term, set_search_term, set_selected, set_installed, open_project };
  for (guint i = 0; i < 2; ++i)
    {
      MeshPageSpec page = provider_page_new (dialog, (MeshContentProvider) i, type, version, loader, metadata, session, cache);
      mesh_download_content_dialog_add_provider (dialog, (MeshContentProvider) i, &page, &actions);
    }
}
