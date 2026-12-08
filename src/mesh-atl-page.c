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

#include "mesh-atl-pack-install-task.h"
#include "mesh-atl-pack-manifest.h"
#include "mesh-atl-pages.h"
#include "mesh-config.h"
#include "mesh-dialogs.h"

#ifdef MESH_MINECRAFT_HTTP
#include "mesh-download.h"
#endif

typedef struct
{
  GtkWindow *dialog;
  MeshMetaIndex *metadata;
#ifdef MESH_MINECRAFT_HTTP
  SoupSession *session;
#endif
  MeshPackCatalogControls controls;
  GListStore *rows;
  GtkCustomFilter *filter;
  GtkCustomSorter *sorter;
  GtkDropDown *sort;
  AtlCatalogueFilter query;
  gboolean open, loaded, changing;
  gchar *logo;
  MeshContentProject *project;
  gulong icon_handler;
  GCancellable *fetch;
} AtlPage;

static AtlPage *
view_for (GtkWidget *page)
{
  return g_object_get_data (G_OBJECT (page), "mesh-atl-page");
}

static void
cancel (GCancellable **slot)
{
  if (*slot)
    g_cancellable_cancel (*slot);
  g_clear_object (slot);
}

static void
clear_logo (AtlPage *view)
{
  if (view->project && g_signal_handler_is_connected (view->project, view->icon_handler))
    g_signal_handler_disconnect (view->project, view->icon_handler);
  g_clear_object (&view->project);
  if (view->logo)
    g_unlink (view->logo);
  g_clear_pointer (&view->logo, g_free);
}

static void
free_view (gpointer data)
{
  AtlPage *view = data;
  cancel (&view->fetch);
  clear_logo (view);
  if (view->dialog)
    g_object_remove_weak_pointer (G_OBJECT (view->dialog), (gpointer *) &view->dialog);
  g_free (view->query.term);
  g_clear_object (&view->metadata);
  g_object_unref (view->rows);
  g_object_unref (view->filter);
  g_object_unref (view->sorter);
#ifdef MESH_MINECRAFT_HTTP
  g_clear_object (&view->session);
#endif
  g_free (view);
}

static MeshAtlPack *
selected_pack (AtlPage *view)
{
  gpointer row = gtk_single_selection_get_selected_item (view->controls.selection);
  return row ? g_object_get_data (G_OBJECT (row), "mesh-atl-pack") : NULL;
}

#ifdef MESH_MINECRAFT_HTTP
typedef struct
{
  gchar *pack, *version;
  SoupSession *session;
  MeshMetaIndex *metadata;
} AtlChoice;

typedef struct
{
  MeshInstanceTask *initial;
  gchar *loader;
  JsonObject *manifest;
} Prepared;

static void
choice_free (gpointer data)
{
  AtlChoice *choice = data;
  g_free (choice->pack);
  g_free (choice->version);
  g_object_unref (choice->session);
  g_clear_object (&choice->metadata);
  g_free (choice);
}

static void
prepared_free (gpointer data)
{
  Prepared *prepared = data;
  g_clear_object (&prepared->initial);
  g_free (prepared->loader);
  g_clear_pointer (&prepared->manifest, json_object_unref);
  g_free (prepared);
}

static AtlChoice *
initial_choice (Prepared *prepared)
{
  return g_object_get_data (G_OBJECT (prepared->initial), "mesh-atl-choice");
}

static void
optional_answered (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) source;
  g_autoptr (GTask) task = data;
  Prepared *prepared = g_task_get_task_data (task);
  g_autoptr (GError) error = NULL;
  g_auto (GStrv) optional = mesh_atl_optional_mod_dialog_finish (result, &error);
  if (!optional)
    {
      if (error)
        g_task_return_error (task, g_steal_pointer (&error));
      else
        g_task_return_pointer (task, NULL, NULL);
      return;
    }
  AtlChoice *choice = initial_choice (prepared);
  const MeshAtlInstallOptions options = {
    .pack = choice->pack,
    .version = choice->version,
    .loader_version = prepared->loader,
    .optional_mods = (const gchar *const *) optional,
    .manifest = prepared->manifest,
  };
  MeshInstanceTask *install = mesh_atl_install_new (&options);
  mesh_instance_task_configure (install, mesh_instance_task_options (prepared->initial));
  g_task_return_pointer (task, install, g_object_unref);
}

static void
choose_optional (GTask *task)
{
  Prepared *prepared = g_task_get_task_data (task);
  GtkWidget *window = g_task_get_source_object (task);
  mesh_atl_optional_mod_dialog_choose (window, prepared->manifest, g_task_get_cancellable (task), optional_answered, g_object_ref (task));
}

static void
choose_loader_done (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) source;
  g_autoptr (GTask) task = data;
  g_autoptr (GError) error = NULL;
  g_autoptr (MeshBaseVersion) selected = mesh_version_select_dialog_finish (result, &error);
  if (selected)
    {
      Prepared *prepared = g_task_get_task_data (task);
      prepared->loader = g_strdup (mesh_base_version_descriptor (selected));
      choose_optional (task);
    }
  else if (error)
    g_task_return_error (task, g_steal_pointer (&error));
  else
    g_task_return_pointer (task, NULL, NULL);
}

static void
manifest_ready (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (GTask) task = data;
  Prepared *prepared = g_task_get_task_data (task);
  g_autoptr (GError) error = NULL;
  g_autoptr (MeshNetResponse) response = mesh_net_action_run_finish (MESH_NET_ACTION (source), result, &error);
  prepared->manifest = response ? mesh_atl_manifest_parse (response->body, &error) : NULL;
  if (!prepared->manifest)
    {
      g_task_return_error (task, g_steal_pointer (&error));
      return;
    }
  GtkWidget *window = g_task_get_source_object (task);
  JsonObject *loader = mesh_json_require_object (json_object_get_member (prepared->manifest, "loader"), "loader", NULL);
  JsonObject *meta = loader ? mesh_json_require_object (json_object_get_member (loader, "metadata"), "metadata", NULL) : NULL;
  if (!loader || !json_object_get_boolean_member_with_default (loader, "choose", FALSE) ||
      (meta && (json_object_get_boolean_member_with_default (meta, "recommended", FALSE) ||
                json_object_get_boolean_member_with_default (meta, "latest", FALSE))))
    {
      choose_optional (task);
      return;
    }
  AtlChoice *choice = initial_choice (prepared);
  const gchar *type = json_object_get_string_member_with_default (loader, "type", "");
  gboolean fabric = g_str_equal (type, "fabric");
  const gchar *uid = fabric ? "net.fabricmc.fabric-loader" : g_str_equal (type, "forge")  ? "net.minecraftforge"
                                                         : g_str_equal (type, "neoforge") ? "net.neoforged"
                                                                                          : NULL;
  if (!uid || !choice->metadata)
    {
      g_task_return_new_error (task, G_IO_ERROR, G_IO_ERROR_NOT_SUPPORTED, "ATLauncher loader metadata is unavailable");
      return;
    }
  const gchar *version = json_object_get_string_member_with_default (prepared->manifest, "minecraft", "");
  g_autoptr (MeshMetaVersionList) versions = mesh_meta_index_get (choice->metadata, uid);
  g_autoptr (MeshVersionProxy) proxy = mesh_meta_version_list_proxy (versions);
  if (!fabric)
    mesh_version_proxy_set_filter (proxy, MESH_VERSION_PARENT, mesh_filter_new_exact (version));
  g_autofree gchar *empty = fabric ? g_strdup (C_ ("AtlPage|", "No versions are currently available")) : mesh_format (C_ ("AtlPage|", "No versions are currently available for Minecraft %1"), (const gchar *[]){ version, NULL });
  const MeshVersionDialogOptions options = { .title = _ ("Choose Version"), .expand_column = -1, .empty = empty, .empty_error = C_ ("AtlPage|", "Couldn't load or download the version lists!") };
  mesh_version_select_dialog_choose (window, MESH_VERSION_LIST (versions), proxy, &options, g_task_get_cancellable (task),
                                     choose_loader_done, g_object_ref (task));
}

static void
prepare (GtkWindow *parent, MeshInstanceTask *initial, gpointer data, GCancellable *cancel_request, GAsyncReadyCallback callback, gpointer user_data)
{
  AtlChoice *choice = data;
  g_autoptr (GTask) task = g_task_new (parent, cancel_request, callback, user_data);
  Prepared *prepared = g_new0 (Prepared, 1);
  prepared->initial = g_object_ref (initial);
  g_task_set_task_data (task, prepared, prepared_free);
  g_autofree gchar *uri = mesh_atl_manifest_uri (choice->pack, choice->version);
  const MeshDownloadOptions options = { .uri = uri, .flags = MESH_DOWNLOAD_NO_MIRRORS, .validation = { .has_maximum_size = TRUE, .maximum_size = 8 * 1024 * 1024 } };
  g_autoptr (MeshNetAction) action = mesh_download_new (choice->session, &options);
  mesh_net_action_run_async (action, cancel_request, NULL, NULL, manifest_ready, g_steal_pointer (&task));
}

typedef struct
{
  GWeakRef page;
  GCancellable *request;
} Request;

static Request *
request_new (GtkWidget *page, GCancellable **slot)
{
  cancel (slot);
  *slot = g_cancellable_new ();
  Request *request = g_new0 (Request, 1);
  g_weak_ref_init (&request->page, page);
  request->request = g_object_ref (*slot);
  return request;
}

static void
request_free (Request *request)
{
  g_weak_ref_clear (&request->page);
  g_object_unref (request->request);
  g_free (request);
}

G_DEFINE_AUTOPTR_CLEANUP_FUNC (Request, request_free)

#endif

static void
logo_ready (MeshContentProject *project, GtkWidget *page)
{
  AtlPage *view = view_for (page);
  if (project != view->project || view->logo)
    return;
  GdkTexture *texture = mesh_content_project_icon (project);
  MeshAtlPack *pack = selected_pack (view);
  if (!texture || !pack)
    return;
  gint descriptor = g_file_open_tmp ("mesh-atl-icon-XXXXXX.png", &view->logo, NULL);
  if (descriptor >= 0)
    {
      g_close (descriptor, NULL);
      if (!gdk_texture_save_to_png (texture, view->logo))
        {
          g_unlink (view->logo);
          g_clear_pointer (&view->logo, g_free);
        }
      if (view->open && view->dialog && view->logo)
        mesh_new_instance_dialog_suggest_icon_file (view->dialog, view->logo, pack->safe_name);
    }
}

#ifdef MESH_MINECRAFT_HTTP
static void
catalogue_ready (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (Request) request = data;
  g_autoptr (GError) error = NULL;
  g_autoptr (MeshNetResponse) response = mesh_net_action_run_finish (MESH_NET_ACTION (source), result, &error);
  g_autoptr (GtkWidget) page = g_weak_ref_get (&request->page);
  if (!page)
    return;
  AtlPage *view = view_for (page);
  if (view->fetch != request->request)
    return;
  g_clear_object (&view->fetch);
  gtk_spinner_stop (view->controls.busy);
  gtk_widget_set_visible (GTK_WIDGET (view->controls.busy), FALSE);
  g_autoptr (GPtrArray) rows = response ? mesh_atl_list_model_parse (response->body, &error) : NULL;
  if (!rows)
    {
      if (error)
        mesh_pack_catalog_message (&view->controls, error->message);
      return;
    }
  view->loaded = TRUE;
  g_list_store_splice (view->rows, 0, g_list_model_get_n_items (G_LIST_MODEL (view->rows)), rows->pdata, rows->len);
}
#endif

static void
suggest (AtlPage *view)
{
  if (!view->open || !view->dialog)
    return;
  MeshAtlPack *pack = selected_pack (view);
  guint i = gtk_drop_down_get_selected (view->controls.versions);
  if (!pack || i >= pack->versions->len)
    {
      mesh_new_instance_dialog_suggest (view->dialog, NULL, NULL);
      return;
    }
  const MeshAtlVersion *version = pack->versions->pdata[i];
  const MeshAtlInstallOptions options = { .pack = pack->name, .version = version->name };
  g_autoptr (MeshInstanceTask) task = mesh_atl_install_new (&options);
#ifdef MESH_MINECRAFT_HTTP
  if (view->session)
    {
      AtlChoice *choice = g_new0 (AtlChoice, 1);
      choice->pack = g_strdup (pack->name);
      choice->version = g_strdup (version->name);
      choice->session = g_object_ref (view->session);
      choice->metadata = view->metadata ? g_object_ref (view->metadata) : NULL;
      g_object_set_data_full (G_OBJECT (task), "mesh-atl-choice", choice, choice_free);
      mesh_new_instance_dialog_set_prepare (task, prepare, choice, NULL);
    }
#endif
  g_autofree gchar *name = g_strconcat (pack->name, " ", version->name, NULL);
  mesh_new_instance_dialog_suggest (view->dialog, name, task);
  if (view->logo)
    mesh_new_instance_dialog_suggest_icon_file (view->dialog, view->logo, pack->safe_name);
  else
    mesh_new_instance_dialog_suggest_icon (view->dialog, "atlauncher");
}

static void
version_selected (GtkDropDown *dropdown, GParamSpec *property, AtlPage *view)
{
  (void) dropdown;
  (void) property;
  if (!view->changing)
    suggest (view);
}

static void
pack_selected (GtkSingleSelection *selection, GParamSpec *property, GtkWidget *page)
{
  (void) property;
  AtlPage *view = view_for (page);
  clear_logo (view);
  MeshContentProject *project = gtk_single_selection_get_selected_item (selection);
  MeshAtlPack *pack = selected_pack (view);
  g_autoptr (GtkStringList) versions = gtk_string_list_new (NULL);
  for (guint i = 0; pack && i < pack->versions->len; ++i)
    gtk_string_list_append (versions, ((MeshAtlVersion *) pack->versions->pdata[i])->name);
  view->changing = TRUE;
  gtk_drop_down_set_model (view->controls.versions, G_LIST_MODEL (versions));
  view->changing = FALSE;
  mesh_pack_catalog_message (&view->controls, pack ? pack->description : "");
  suggest (view);
  if (project)
    {
      view->project = g_object_ref (project);
      view->icon_handler = g_signal_connect_object (project, "icon-changed", G_CALLBACK (logo_ready), page, 0);
      logo_ready (project, page);
#ifdef MESH_MINECRAFT_HTTP
      mesh_content_project_load_icon (project, view->session, NULL);
#endif
    }
}

static void
search (GtkWidget *control, AtlPage *view)
{
  (void) control;
  g_free (view->query.term);
  view->query.term = g_strstrip (g_utf8_casefold (gtk_editable_get_text (GTK_EDITABLE (view->controls.search)), -1));
  gtk_filter_changed (GTK_FILTER (view->filter), GTK_FILTER_CHANGE_DIFFERENT);
}

static void
sort_changed (GtkDropDown *drop, GParamSpec *property, AtlPage *view)
{
  (void) property;
  view->query.sort = gtk_drop_down_get_selected (drop);
  gtk_sorter_changed (GTK_SORTER (view->sorter), GTK_SORTER_CHANGE_DIFFERENT);
}

static void
opened (GtkWidget *page)
{
  AtlPage *view = view_for (page);
  view->open = TRUE;
#ifdef MESH_MINECRAFT_HTTP
  if (view->session && !view->loaded && !view->fetch)
    {
      g_autofree gchar *uri = g_strconcat (mesh_build_config.atl_download_server_url, "launcher/json/packsnew.json", NULL);
      const MeshDownloadOptions options = { .uri = uri, .flags = MESH_DOWNLOAD_NO_MIRRORS, .validation = { .has_maximum_size = TRUE, .maximum_size = 32 * 1024 * 1024 } };
      g_autoptr (MeshNetAction) action = mesh_download_new (view->session, &options);
      Request *request = request_new (page, &view->fetch);
      gtk_widget_set_visible (GTK_WIDGET (view->controls.busy), TRUE);
      gtk_spinner_start (view->controls.busy);
      mesh_net_action_run_async (action, request->request, NULL, NULL, catalogue_ready, request);
    }
#endif
  suggest (view);
}

static void
closed (GtkWidget *page)
{
  view_for (page)->open = FALSE;
}

MeshPageSpec
mesh_atl_page_new (GtkWindow *dialog, MeshMetaIndex *metadata, SoupSession *session, MeshHttpCache *cache)
{
  AtlPage *view = g_new0 (AtlPage, 1);
  view->dialog = dialog;
  g_object_add_weak_pointer (G_OBJECT (dialog), (gpointer *) &view->dialog);
  view->metadata = metadata ? g_object_ref (metadata) : NULL;
#ifdef MESH_MINECRAFT_HTTP
  view->session = session ? g_object_ref (session) : NULL;
#endif
  view->rows = g_list_store_new (MESH_TYPE_CONTENT_PROJECT);
  view->filter = gtk_custom_filter_new (mesh_atl_filter_matches, &view->query, NULL);
  view->sorter = gtk_custom_sorter_new (mesh_atl_filter_compare, &view->query, NULL);
  GtkFilterListModel *filtered = gtk_filter_list_model_new (G_LIST_MODEL (g_object_ref (view->rows)), GTK_FILTER (g_object_ref (view->filter)));
  g_autoptr (GtkSortListModel) sorted = gtk_sort_list_model_new (G_LIST_MODEL (filtered), GTK_SORTER (g_object_ref (view->sorter)));
  view->controls = mesh_pack_catalog_controls_new (G_LIST_MODEL (sorted), session, cache, "AtlPage|", "ATLauncherPacks", TRUE, TRUE);
  GtkWidget *page = view->controls.widget;
  g_object_set_data_full (G_OBJECT (page), "mesh-atl-page", view, free_view);
  const gchar *labels[] = {
    C_ ("Atl::FilterModel|", "Sort by popularity"),
    C_ ("Atl::FilterModel|", "Sort by name"),
    C_ ("Atl::FilterModel|", "Sort by game version"),
    NULL,
  };
  view->sort = GTK_DROP_DOWN (gtk_drop_down_new_from_strings (labels));
  gtk_accessible_update_property (GTK_ACCESSIBLE (view->sort), GTK_ACCESSIBLE_PROPERTY_LABEL, _ ("Sort By"), -1);
  gtk_box_append (GTK_BOX (view->controls.header), GTK_WIDGET (view->sort));
  GtkWidget *note = gtk_label_new (C_ ("AtlPage|", "Warning: This is still a work in progress. If you run into issues with the imported modpack, it may be a bug."));
  gtk_label_set_wrap (GTK_LABEL (note), TRUE);
  gtk_label_set_xalign (GTK_LABEL (note), 0);
  gtk_box_insert_child_after (GTK_BOX (page), note, view->controls.header);
  g_signal_connect_object (view->controls.selection, "notify::selected-item", G_CALLBACK (pack_selected), page, 0);
  g_signal_connect (view->controls.versions, "notify::selected", G_CALLBACK (version_selected), view);
  g_signal_connect (view->controls.search, "activate", G_CALLBACK (search), view);
  g_signal_connect (view->controls.search_button, "clicked", G_CALLBACK (search), view);
  g_signal_connect (view->sort, "notify::selected", G_CALLBACK (sort_changed), view);
  return (MeshPageSpec){ .id = "atl", .title = C_ ("AtlPage|", "ATLauncher"), .help = "ATL-platform", .content = page, .opened = opened, .closed = closed };
}
