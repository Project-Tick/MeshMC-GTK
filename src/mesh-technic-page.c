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

#include "mesh-dialogs.h"
#include "mesh-single-zip-pack-install-task.h"
#include "mesh-solder-pack-install-task.h"
#include "mesh-solder-pack-manifest.h"
#include "mesh-technic-pages.h"

#ifdef MESH_MINECRAFT_HTTP
#include "mesh-download.h"
#endif

typedef struct
{
  GtkWindow *dialog;
  GListStore *rows;
  MeshPackCatalogControls controls;
  MeshTechnicPack pack;
  gchar *last_term, *logo;
#ifdef MESH_MINECRAFT_HTTP
  SoupSession *session;
#endif
  GCancellable *search, *details, *icon;
  gboolean opened;
} TechnicPage;

static TechnicPage *
view_for (GtkWidget *page)
{
  return g_object_get_data (G_OBJECT (page), "mesh-technic-page");
}

static void
stop (GCancellable **slot)
{
  if (*slot)
    g_cancellable_cancel (*slot);
  g_clear_object (slot);
}

static void
free_view (gpointer data)
{
  TechnicPage *view = data;
  stop (&view->search);
  stop (&view->details);
  stop (&view->icon);
  if (view->dialog)
    g_object_remove_weak_pointer (G_OBJECT (view->dialog), (gpointer *) &view->dialog);
  if (view->logo)
    g_unlink (view->logo);
  g_free (view->logo);
  g_free (view->last_term);
  g_object_unref (view->rows);
  mesh_technic_pack_clear (&view->pack);
#ifdef MESH_MINECRAFT_HTTP
  g_clear_object (&view->session);
#endif
  g_free (view);
}

static const MeshContentProjectInfo *
selected (TechnicPage *view)
{
  MeshContentProject *item = gtk_single_selection_get_selected_item (view->controls.selection);
  return item ? mesh_content_project_info (item) : NULL;
}

static void
suggest (TechnicPage *view)
{
  if (!view->opened || !view->dialog)
    return;
  const MeshContentProjectInfo *info = selected (view);
  GtkStringObject *item = gtk_drop_down_get_selected_item (view->controls.versions);
  const gchar *version = item ? gtk_string_object_get_string (item) : NULL;
  if (!info || !version || !*version || !view->pack.url)
    {
      mesh_new_instance_dialog_suggest (view->dialog, NULL, NULL);
      return;
    }
  g_autoptr (MeshInstanceTask) task = view->pack.endpoint ? mesh_solder_install_new (view->pack.endpoint, version, view->pack.minecraft) : mesh_technic_zip_install_new (view->pack.url, view->pack.minecraft);
  g_autofree gchar *name = g_strconcat (info->name, " ", version, NULL);
  mesh_new_instance_dialog_suggest (view->dialog, name, task);
  if (view->logo)
    {
      g_autofree gchar *key = g_strconcat ("technic_", info->slug, NULL);
      mesh_new_instance_dialog_suggest_icon_file (view->dialog, view->logo, key);
    }
  else
    mesh_new_instance_dialog_suggest_icon (view->dialog, "technic");
}

static void
version_changed (GtkDropDown *box, GParamSpec *property, TechnicPage *view)
{
  (void) box;
  (void) property;
  suggest (view);
}

static void
set_versions (TechnicPage *view, const gchar *preferred)
{
  g_autoptr (GtkStringList) names = gtk_string_list_new (NULL);
  guint position = 0;
  if (view->pack.versions)
    {
      guint count = g_strv_length (view->pack.versions);
      for (guint i = 0; i < count; ++i)
        {
          const gchar *name = view->pack.versions[count - i - 1];
          if (g_strcmp0 (name, preferred) == 0)
            position = i;
          gtk_string_list_append (names, name);
        }
    }
  else if (view->pack.current && *view->pack.current)
    gtk_string_list_append (names, view->pack.current);
  gtk_drop_down_set_model (view->controls.versions, G_LIST_MODEL (names));
  gtk_drop_down_set_selected (view->controls.versions, position);
  suggest (view);
}

static void
show_description (TechnicPage *view)
{
  const MeshContentProjectInfo *info = selected (view);
  if (!info)
    {
      mesh_pack_catalog_message (&view->controls, "");
      return;
    }
  g_autofree gchar *title = g_markup_escape_text (info->name, -1);
  g_autofree gchar *url = view->pack.website ? g_markup_escape_text (view->pack.website, -1) : NULL;
  g_autofree gchar *name = url && *url ? g_strdup_printf ("<a href=\"%s\">%s</a>", url, title) : g_strdup (title);
  g_autofree gchar *author = view->pack.author && *view->pack.author ? g_markup_escape_text (view->pack.author, -1) : NULL;
  g_autofree gchar *text = g_strconcat (name, author ? "<br>" : "", author ? C_ ("TechnicPage|", " by ") : "", author ? author : "",
                                        "<br><br>", view->pack.description ? view->pack.description : "", NULL);
  mesh_project_description_page_set_html (view->controls.details, text, view->pack.website);
}

#ifdef MESH_MINECRAFT_HTTP
typedef enum
{
  CATALOGUE,
  DETAIL,
  SOLDER,
  ICON
} RequestKind;
typedef struct
{
  GWeakRef page;
  GCancellable *cancellable;
  RequestKind kind;
  gboolean single;
} Request;

static void
done (GObject *source, GAsyncResult *result, gpointer data);

static void
fetch (GtkWidget *page, const gchar *uri, GCancellable **slot, RequestKind kind, gboolean single)
{
  TechnicPage *view = view_for (page);
  if (!view->session || !uri)
    return;
  stop (slot);
  *slot = g_cancellable_new ();
  Request *request = g_new0 (Request, 1);
  g_weak_ref_init (&request->page, page);
  request->kind = kind;
  request->single = single;
  request->cancellable = g_object_ref (*slot);
  const MeshDownloadOptions options = { .uri = uri, .flags = MESH_DOWNLOAD_NO_MIRRORS, .validation = { .has_maximum_size = TRUE, .maximum_size = 8 * 1024 * 1024 } };
  g_autoptr (MeshNetAction) action = mesh_download_new (view->session, &options);
  mesh_net_action_run_async (action, *slot, NULL, NULL, done, request);
}

static void
request_free (Request *request)
{
  g_weak_ref_clear (&request->page);
  g_object_unref (request->cancellable);
  g_free (request);
}

G_DEFINE_AUTOPTR_CLEANUP_FUNC (Request, request_free)

static void
use_icon (TechnicPage *view, GBytes *body)
{
  g_autoptr (GdkTexture) texture = gdk_texture_new_from_bytes (body, NULL);
  if (!texture)
    return;
  gint fd = g_file_open_tmp ("mesh-technic-icon-XXXXXX.png", &view->logo, NULL);
  if (fd < 0)
    return;
  g_close (fd, NULL);
  if (!gdk_texture_save_to_png (texture, view->logo))
    {
      g_unlink (view->logo);
      g_clear_pointer (&view->logo, g_free);
    }
  suggest (view);
}

static void
done (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (Request) request = data;
  g_autoptr (GError) error = NULL;
  g_autoptr (MeshNetResponse) response = mesh_net_action_run_finish (MESH_NET_ACTION (source), result, &error);
  g_autoptr (GtkWidget) page = g_weak_ref_get (&request->page);
  if (!page)
    return;
  TechnicPage *view = view_for (page);
  GCancellable **slot = request->kind == CATALOGUE ? &view->search : request->kind == ICON ? &view->icon
                                                                                           : &view->details;
  if (*slot != request->cancellable)
    return;
  g_clear_object (slot);
  if (request->kind == CATALOGUE)
    {
      gtk_spinner_stop (view->controls.busy);
      gtk_widget_set_visible (GTK_WIDGET (view->controls.busy), FALSE);
      g_autoptr (GPtrArray) rows = response ? mesh_technic_model_parse_results (response->body, request->single, &error) : NULL;
      if (rows)
        g_list_store_splice (view->rows, 0, g_list_model_get_n_items (G_LIST_MODEL (view->rows)), rows->pdata, rows->len);
      else
        g_clear_pointer (&view->last_term, g_free);
    }
  else if (request->kind == DETAIL)
    {
      const MeshContentProjectInfo *info = selected (view);
      if (response && info && mesh_technic_model_parse_detail (response->body, info->slug, &view->pack, &error))
        {
          show_description (view);
          set_versions (view, view->pack.current);
          if (view->pack.endpoint)
            fetch (page, view->pack.endpoint, &view->details, SOLDER, FALSE);
        }
    }
  else if (request->kind == SOLDER && response)
    {
      g_autofree gchar *recommendation = NULL;
      g_strfreev (view->pack.versions);
      view->pack.versions = mesh_solder_versions_parse (response->body, &recommendation, NULL, &error);
      if (view->pack.versions)
        set_versions (view, recommendation);
    }
  else if (request->kind == ICON && response)
    use_icon (view, response->body);
  if (error && (request->kind == CATALOGUE || request->kind == DETAIL) && !g_error_matches (error, G_IO_ERROR, G_IO_ERROR_CANCELLED))
    mesh_pack_catalog_message (&view->controls, error->message);
}
#endif

static void
pack_selected (GtkSingleSelection *selection, GParamSpec *property, GtkWidget *page)
{
  (void) selection;
  (void) property;
  TechnicPage *view = view_for (page);
  stop (&view->details);
  stop (&view->icon);
  if (view->logo)
    g_unlink (view->logo);
  g_clear_pointer (&view->logo, g_free);
  mesh_technic_pack_clear (&view->pack);
  set_versions (view, NULL);
  show_description (view);
#ifdef MESH_MINECRAFT_HTTP
  const MeshContentProjectInfo *info = selected (view);
  if (info)
    {
      g_autofree gchar *uri = mesh_technic_pack_uri (info->slug);
      fetch (page, uri, &view->details, DETAIL, FALSE);
      if (info->icon && g_str_has_prefix (info->icon, "https://"))
        fetch (page, info->icon, &view->icon, ICON, FALSE);
    }
#endif
}

static void
search (GtkWidget *control, GtkWidget *page)
{
  (void) control;
  TechnicPage *view = view_for (page);
#ifdef MESH_MINECRAFT_HTTP
  if (view->session)
    {
      g_autofree gchar *term = g_strstrip (g_strdup (gtk_editable_get_text (GTK_EDITABLE (view->controls.search))));
      if (g_strcmp0 (term, view->last_term) == 0)
        return;
      g_set_str (&view->last_term, term);
      g_list_store_remove_all (view->rows);
      gboolean single;
      g_autofree gchar *uri = mesh_technic_search_uri (term, &single);
      gtk_spinner_start (view->controls.busy);
      gtk_widget_set_visible (GTK_WIDGET (view->controls.busy), TRUE);
      fetch (page, uri, &view->search, CATALOGUE, single);
    }
#endif
  suggest (view);
}

static void
opened (GtkWidget *page)
{
  view_for (page)->opened = TRUE;
  search (NULL, page);
  suggest (view_for (page));
}

static void
closed (GtkWidget *page)
{
  view_for (page)->opened = FALSE;
}

MeshPageSpec
mesh_technic_page_new (GtkWindow *dialog, SoupSession *session, MeshHttpCache *cache)
{
  TechnicPage *view = g_new0 (TechnicPage, 1);
  view->dialog = dialog;
  g_object_add_weak_pointer (G_OBJECT (dialog), (gpointer *) &view->dialog);
  view->rows = g_list_store_new (MESH_TYPE_CONTENT_PROJECT);
#ifdef MESH_MINECRAFT_HTTP
  view->session = session ? g_object_ref (session) : NULL;
#endif
  view->controls = mesh_pack_catalog_controls_new (G_LIST_MODEL (view->rows), session, cache, "TechnicPage|", "TechnicPacks", TRUE, TRUE);
  GtkWidget *page = view->controls.widget;
  g_object_set_data_full (G_OBJECT (page), "mesh-technic-page", view, free_view);
  gtk_search_entry_set_placeholder_text (view->controls.search, C_ ("TechnicPage|", "Search and filter ..."));
  g_signal_connect_object (view->controls.search, "activate", G_CALLBACK (search), page, 0);
  g_signal_connect_object (view->controls.search_button, "clicked", G_CALLBACK (search), page, 0);
  g_signal_connect_object (view->controls.selection, "notify::selected-item", G_CALLBACK (pack_selected), page, 0);
  g_signal_connect (view->controls.versions, "notify::selected", G_CALLBACK (version_changed), view);
  return (MeshPageSpec){ .id = "technic", .title = C_ ("TechnicPage|", "Technic"), .help = "Technic-platform", .content = page, .opened = opened, .closed = closed };
}
