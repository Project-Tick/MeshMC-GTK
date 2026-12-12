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

#include "mesh-config.h"
#include "mesh-dialogs.h"
#include "mesh-ftb-legacy-pages.h"
#include "mesh-ftb-pack-fetch-task.h"
#include "mesh-ftb-pack-install-task.h"
#include "mesh-json-format.h"
#include "mesh-private-pack-manager.h"

#ifdef MESH_MINECRAFT_HTTP
#include "mesh-download.h"
#endif

typedef struct
{
  GtkWindow *dialog;
  GtkStack *tabs;
  GtkDropDown *order;
  GtkWidget *remove;
  MeshPackCatalogControls panes[3];
  GListStore *rows[3];
  GtkCustomSorter *sorters[3];
  gchar *private_path;
  GHashTable *private_codes;
  GCancellable *pending;
#ifdef MESH_MINECRAFT_HTTP
  SoupSession *session;
  GCancellable *icon;
#endif
  gchar *logo;
  guint sort, active, requests[3];
  gboolean open, initialized;
} LegacyFtbPage;

typedef struct
{
  GWeakRef page;
  MeshFtbPackType type;
  gchar *code;
} Request;

typedef struct
{
  GtkWidget *page;
  gchar *code;
} RemovePack;

static LegacyFtbPage *
view_for (GtkWidget *page)
{
  return g_object_get_data (G_OBJECT (page), "mesh-ftb-legacy-page");
}

static void
clear_logo (LegacyFtbPage *view)
{
#ifdef MESH_MINECRAFT_HTTP
  if (view->icon)
    g_cancellable_cancel (view->icon);
  g_clear_object (&view->icon);
#endif
  if (view->logo)
    g_unlink (view->logo);
  g_clear_pointer (&view->logo, g_free);
}

static void
free_view (gpointer data)
{
  LegacyFtbPage *view = data;
  clear_logo (view);
  if (view->dialog)
    g_object_remove_weak_pointer (G_OBJECT (view->dialog), (gpointer *) &view->dialog);
  for (guint i = 0; i < 3; ++i)
    {
      g_object_unref (view->rows[i]);
      g_object_unref (view->sorters[i]);
    }
  if (view->pending)
    g_cancellable_cancel (view->pending);
  g_clear_object (&view->pending);
  g_hash_table_unref (view->private_codes);
#ifdef MESH_MINECRAFT_HTTP
  g_clear_object (&view->session);
#endif
  g_free (view->private_path);
  g_free (view);
}

static void
request_free (Request *request)
{
  g_weak_ref_clear (&request->page);
  g_free (request->code);
  g_free (request);
}

G_DEFINE_AUTOPTR_CLEANUP_FUNC (Request, request_free)

static const MeshFtbPack *
selected (LegacyFtbPage *view)
{
  gpointer row = gtk_single_selection_get_selected_item (view->panes[view->active].selection);
  return row ? g_object_get_data (G_OBJECT (row), "mesh-ftb-pack") : NULL;
}

static void
suggest (LegacyFtbPage *view)
{
  if (!view->open || !view->dialog)
    return;
  const MeshFtbPack *pack = selected (view);
  GtkStringObject *version = gtk_drop_down_get_selected_item (view->panes[view->active].versions);
  g_autoptr (MeshInstanceTask) task = pack && !pack->broken && version ? mesh_ftb_install_new (pack, gtk_string_object_get_string (version)) : NULL;
  mesh_new_instance_dialog_suggest (view->dialog, task ? pack->name : NULL, task);
  if (!task)
    return;
  mesh_new_instance_dialog_suggest_icon (view->dialog, "ftb_logo");
  if (view->logo)
    {
      g_autofree gchar *key = g_path_get_basename (pack->logo);
      gchar *extension = strrchr (key, '.');
      if (extension)
        *extension = '\0';
      g_autofree gchar *name = g_ascii_strncasecmp (key, "ftb", 3) == 0 ? g_strdup (key) : g_strconcat ("ftb_", key, NULL);
      mesh_new_instance_dialog_suggest_icon_file (view->dialog, view->logo, name);
    }
}

#ifdef MESH_MINECRAFT_HTTP
typedef struct
{
  GWeakRef page;
  GCancellable *cancellable;
} LogoRequest;

static void
logo_finished (GObject *source, GAsyncResult *result, gpointer data)
{
  LogoRequest *request = data;
  g_autoptr (MeshNetResponse) response = mesh_net_action_run_finish (MESH_NET_ACTION (source), result, NULL);
  g_autoptr (GtkWidget) page = g_weak_ref_get (&request->page);
  if (page)
    {
      LegacyFtbPage *view = view_for (page);
      if (view->icon == request->cancellable)
        {
          g_clear_object (&view->icon);
          g_autoptr (GdkTexture) texture = response ? gdk_texture_new_from_bytes (response->body, NULL) : NULL;
          gint fd = texture ? g_file_open_tmp ("mesh-legacy-logo-XXXXXX.png", &view->logo, NULL) : -1;
          if (fd >= 0)
            {
              g_close (fd, NULL);
              if (!gdk_texture_save_to_png (texture, view->logo))
                clear_logo (view);
              suggest (view);
            }
        }
    }
  g_weak_ref_clear (&request->page);
  g_object_unref (request->cancellable);
  g_free (request);
}

static void
fetch_logo (GtkWidget *page, const MeshFtbPack *pack)
{
  LegacyFtbPage *view = view_for (page);
  if (!view->session || !mesh_meta_valid_segment (pack->logo))
    return;
  g_autofree gchar *encoded = g_uri_escape_string (pack->logo, NULL, FALSE);
  g_autofree gchar *uri = g_strconcat (mesh_build_config.legacy_ftb_cdn_base_url, "static/", encoded, NULL);
  const MeshDownloadOptions options = { .uri = uri, .flags = MESH_DOWNLOAD_NO_MIRRORS, .validation = { .has_maximum_size = TRUE, .maximum_size = 5 * 1024 * 1024 } };
  g_autoptr (MeshNetAction) action = mesh_download_new (view->session, &options);
  view->icon = g_cancellable_new ();
  LogoRequest *request = g_new0 (LogoRequest, 1);
  request->cancellable = g_object_ref (view->icon);
  g_weak_ref_init (&request->page, page);
  mesh_net_action_run_async (action, view->icon, NULL, NULL, logo_finished, request);
}
#endif

static void
display_selection (GtkWidget *page)
{
  LegacyFtbPage *view = view_for (page);
  clear_logo (view);
  const MeshFtbPack *pack = selected (view);
  MeshPackCatalogControls *pane = &view->panes[view->active];
  gtk_widget_set_sensitive (view->remove, view->active == MESH_FTB_PRIVATE && pack != NULL);
  g_autoptr (GtkStringList) versions = gtk_string_list_new (NULL);
  if (pack)
    {
      g_autofree gchar *author = g_markup_escape_text (pack->author, -1);
      g_autofree gchar *game = g_markup_escape_text (pack->minecraft, -1);
      g_autofree gchar *description = g_markup_escape_text (pack->description, -1);
      g_autoptr (GString) html = g_string_new (NULL);
      g_string_append_printf (html, "Pack by <b>%s</b><br>Minecraft %s<br><br>%s", author, game, description);
      g_auto (GStrv) mods = g_strsplit (pack->mods, ";", -1);
      g_string_append (html, "<ul>");
      for (guint i = 0; mods[i]; ++i)
        if (*mods[i])
          {
            g_autofree gchar *mod = g_markup_escape_text (mods[i], -1);
            g_string_append_printf (html, "<li>%s</li>", mod);
          }
      g_string_append (html, "</ul>");
      mesh_project_description_page_set_html (pane->details, html->str, NULL);
      for (guint i = 0; pack->old_versions && pack->old_versions[i]; ++i)
        gtk_string_list_append (versions, pack->old_versions[i]);
      if (*pack->version && (!pack->old_versions || !g_strv_contains ((const gchar *const *) pack->old_versions, pack->version)))
        gtk_string_list_append (versions, pack->version);
#ifdef MESH_MINECRAFT_HTTP
      fetch_logo (page, pack);
#endif
    }
  else
    mesh_pack_catalog_message (pane, "");
  gtk_drop_down_set_model (pane->versions, G_LIST_MODEL (versions));
  suggest (view);
}

static void
selection_changed (GtkSingleSelection *selection, GParamSpec *property, GtkWidget *page)
{
  (void) property;
  LegacyFtbPage *view = view_for (page);
  if (view->panes[view->active].selection == selection)
    display_selection (page);
}

static void
version_changed (GtkDropDown *box, GParamSpec *property, GtkWidget *page)
{
  (void) property;
  LegacyFtbPage *view = view_for (page);
  if (view->panes[view->active].versions == box)
    suggest (view);
}

static void
tab_changed (GtkStack *stack, GParamSpec *property, GtkWidget *page)
{
  (void) property;
  LegacyFtbPage *view = view_for (page);
  GtkWidget *child = gtk_stack_get_visible_child (stack);
  for (guint i = 0; i < 3; ++i)
    if (child == view->panes[i].widget)
      {
        view->active = i;
        display_selection (page);
        break;
      }
}

static void
sort_changed (GtkDropDown *box, GParamSpec *property, GtkWidget *page)
{
  (void) property;
  LegacyFtbPage *view = view_for (page);
  view->sort = gtk_drop_down_get_selected (box);
  for (guint i = 0; i < 3; ++i)
    gtk_sorter_changed (GTK_SORTER (view->sorters[i]), GTK_SORTER_CHANGE_DIFFERENT);
}

static void
show_error (GtkWidget *page, GError *error)
{
  if (error && gtk_widget_get_root (page))
    mesh_custom_message_box_show (page, _ ("Error"), error->message);
}

static void
removed (GObject *source, GAsyncResult *result, gpointer data)
{
  RemovePack *request = data;
  GtkWidget *page = request->page;
  LegacyFtbPage *view = view_for (page);
  const gchar *response = adw_alert_dialog_choose_finish (ADW_ALERT_DIALOG (source), result);
  if (g_strcmp0 (response, "remove") == 0 && g_hash_table_remove (view->private_codes, request->code))
    {
      g_autoptr (GError) error = NULL;
      if (!mesh_ftb_private_codes_write (view->private_path, view->private_codes, &error))
        {
          g_hash_table_add (view->private_codes, g_strdup (request->code));
          show_error (page, error);
        }
      else
        {
          GListStore *rows = view->rows[MESH_FTB_PRIVATE];
          for (guint i = g_list_model_get_n_items (G_LIST_MODEL (rows)); i > 0; --i)
            {
              g_autoptr (MeshContentProject) row = g_list_model_get_item (G_LIST_MODEL (rows), i - 1);
              MeshFtbPack *pack = g_object_get_data (G_OBJECT (row), "mesh-ftb-pack");
              if (g_strcmp0 (pack->code, request->code) == 0)
                g_list_store_remove (rows, i - 1);
            }
        }
    }
  g_object_unref (page);
  g_free (request->code);
  g_free (request);
}

static void
confirm_remove (GtkWidget *page, const gchar *title, const gchar *message, const gchar *code)
{
  if (!gtk_widget_get_root (page))
    return;
  AdwAlertDialog *dialog = ADW_ALERT_DIALOG (adw_alert_dialog_new (title, message));
  adw_alert_dialog_add_responses (dialog, "cancel", _ ("No"), "remove", _ ("Yes"), NULL);
  adw_alert_dialog_set_close_response (dialog, "cancel");
  adw_alert_dialog_set_default_response (dialog, "cancel");
  adw_alert_dialog_set_response_appearance (dialog, "remove", ADW_RESPONSE_DESTRUCTIVE);
  RemovePack *request = g_new0 (RemovePack, 1);
  request->page = g_object_ref (page);
  request->code = g_strdup (code);
  adw_alert_dialog_choose (dialog, page, NULL, removed, request);
}

static void
remove_clicked (GtkButton *button, GtkWidget *page)
{
  (void) button;
  LegacyFtbPage *view = view_for (page);
  const MeshFtbPack *pack = selected (view);
  if (view->active == MESH_FTB_PRIVATE && pack)
    {
      g_autofree gchar *question = mesh_format (C_ ("LegacyFTB::Page|", "Are you sure you want to remove pack %1?"), (const gchar *[]){ pack->name, NULL });
      confirm_remove (page, C_ ("LegacyFTB::Page|", "Remove pack"), question, pack->code);
    }
}

static void
catalogue_fetched (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) source;
  g_autoptr (Request) request = data;
  g_autoptr (GError) error = NULL;
  g_autoptr (GPtrArray) packs = mesh_ftb_catalogue_fetch_finish (result, &error);
  g_autoptr (GtkWidget) page = g_weak_ref_get (&request->page);
  if (!page)
    return;
  LegacyFtbPage *view = view_for (page);
  if (--view->requests[request->type] == 0)
    {
      GtkSpinner *spinner = view->panes[request->type].busy;
      gtk_spinner_stop (spinner);
      gtk_widget_set_visible (GTK_WIDGET (spinner), FALSE);
    }
  if (request->code && !g_hash_table_contains (view->private_codes, request->code))
    return;
  if (packs && packs->len)
    mesh_ftb_list_model_add (view->rows[request->type], packs);
  else if (request->code && !g_error_matches (error, G_IO_ERROR, G_IO_ERROR_CANCELLED))
    {
      g_autofree gchar *question = mesh_format (C_ ("LegacyFTB::Page|", "Failed to download pack information for code %1.\nShould it be removed now?"), (const gchar *[]){ request->code, NULL });
      confirm_remove (page, C_ ("LegacyFTB::Page|", "FTB private packs"), question, request->code);
    }
  else if (error)
    mesh_pack_catalog_message (&view->panes[request->type], error->message);
}

static void
request (GtkWidget *page, MeshFtbPackType type, const gchar *code)
{
  LegacyFtbPage *view = view_for (page);
  Request *request = g_new0 (Request, 1);
  request->type = type;
  request->code = g_strdup (code);
  g_weak_ref_init (&request->page, page);
  if (view->requests[type]++ == 0)
    {
      GtkSpinner *spinner = view->panes[type].busy;
      gtk_widget_set_visible (GTK_WIDGET (spinner), TRUE);
      gtk_spinner_start (spinner);
    }
  mesh_ftb_catalogue_fetch_async (type, code, view->pending, catalogue_fetched, request);
}

static void
code_chosen (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (GtkWidget) page = data;
  AdwAlertDialog *dialog = ADW_ALERT_DIALOG (source);
  const gchar *response = adw_alert_dialog_choose_finish (dialog, result);
  if (g_strcmp0 (response, "add"))
    return;
  GtkEditable *entry = GTK_EDITABLE (adw_alert_dialog_get_extra_child (dialog));
  g_autofree gchar *code = g_strstrip (g_strdup (gtk_editable_get_text (entry)));
  LegacyFtbPage *view = view_for (page);
  if (!*code || g_hash_table_contains (view->private_codes, code))
    return;
  g_hash_table_add (view->private_codes, g_strdup (code));
  g_autoptr (GError) error = NULL;
  if (mesh_ftb_private_codes_write (view->private_path, view->private_codes, &error))
    request (page, MESH_FTB_PRIVATE, code);
  else
    {
      g_hash_table_remove (view->private_codes, code);
      show_error (page, error);
    }
}

static void
add_clicked (GtkButton *button, GtkWidget *page)
{
  (void) button;
  AdwAlertDialog *dialog = ADW_ALERT_DIALOG (adw_alert_dialog_new (C_ ("LegacyFTB::Page|", "Add FTB pack"), C_ ("LegacyFTB::Page|", "Enter pack code:")));
  GtkWidget *entry = gtk_entry_new ();
  gtk_entry_set_activates_default (GTK_ENTRY (entry), TRUE);
  adw_alert_dialog_set_extra_child (dialog, entry);
  adw_alert_dialog_add_responses (dialog, "cancel", _ ("Cancel"), "add", _ ("OK"), NULL);
  adw_alert_dialog_set_close_response (dialog, "cancel");
  adw_alert_dialog_set_default_response (dialog, "add");
  adw_alert_dialog_set_response_appearance (dialog, "add", ADW_RESPONSE_SUGGESTED);
  adw_alert_dialog_choose (dialog, page, NULL, code_chosen, g_object_ref (page));
}

static void
opened (GtkWidget *page)
{
  LegacyFtbPage *view = view_for (page);
  view->open = TRUE;
  if (!view->initialized)
    {
      view->initialized = TRUE;
      request (page, MESH_FTB_PUBLIC, NULL);
      request (page, MESH_FTB_THIRD_PARTY, NULL);
      GHashTableIter iter;
      gpointer code;
      g_hash_table_iter_init (&iter, view->private_codes);
      while (g_hash_table_iter_next (&iter, &code, NULL))
        request (page, MESH_FTB_PRIVATE, code);
    }
  suggest (view);
}

static void
closed (GtkWidget *page)
{
  view_for (page)->open = FALSE;
}

MeshPageSpec
mesh_ftb_legacy_page_new (GtkWindow *dialog, const gchar *data_directory, SoupSession *session, MeshHttpCache *cache)
{
  GtkWidget *page = gtk_scrolled_window_new ();
  GtkWidget *body = gtk_box_new (GTK_ORIENTATION_VERTICAL, 8);
  gtk_scrolled_window_set_policy (GTK_SCROLLED_WINDOW (page), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
  gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (page), body);
  LegacyFtbPage *view = g_new0 (LegacyFtbPage, 1);
  view->dialog = dialog;
  g_object_add_weak_pointer (G_OBJECT (dialog), (gpointer *) &view->dialog);
  view->pending = g_cancellable_new ();
  view->private_path = g_build_filename (data_directory, "private_packs.txt", NULL);
  view->private_codes = mesh_ftb_private_codes_read (view->private_path, NULL);
  if (!view->private_codes)
    view->private_codes = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, NULL);
#ifdef MESH_MINECRAFT_HTTP
  view->session = session ? g_object_ref (session) : NULL;
#endif
  g_object_set_data_full (G_OBJECT (page), "mesh-ftb-legacy-page", view, free_view);
  AdwWrapBox *header = ADW_WRAP_BOX (adw_wrap_box_new ());
  adw_wrap_box_set_child_spacing (header, 8);
  adw_wrap_box_set_line_spacing (header, 8);
  view->tabs = GTK_STACK (gtk_stack_new ());
  GtkWidget *switcher = gtk_stack_switcher_new ();
  gtk_stack_switcher_set_stack (GTK_STACK_SWITCHER (switcher), view->tabs);
  gtk_widget_set_hexpand (switcher, TRUE);
  gtk_widget_set_halign (switcher, GTK_ALIGN_START);
  adw_wrap_box_append (header, switcher);
  const gchar *labels[] = {
    C_ ("LegacyFTB::FilterModel|", "Sort by game version"),
    C_ ("LegacyFTB::FilterModel|", "Sort by name"),
    NULL,
  };
  view->order = GTK_DROP_DOWN (gtk_drop_down_new_from_strings (labels));
  adw_wrap_box_append (header, GTK_WIDGET (view->order));
  gtk_box_append (GTK_BOX (body), GTK_WIDGET (header));
  gtk_widget_set_vexpand (GTK_WIDGET (view->tabs), TRUE);
  gtk_box_append (GTK_BOX (body), GTK_WIDGET (view->tabs));

  const gchar *ids[] = { "public", "third-party", "private" };
  const gchar *titles[] = { NC_ ("LegacyFTB::Page|", "Public"), NC_ ("LegacyFTB::Page|", "3rd Party"), NC_ ("LegacyFTB::Page|", "Private") };
  for (guint i = 0; i < 3; ++i)
    {
      view->rows[i] = g_list_store_new (MESH_TYPE_CONTENT_PROJECT);
      view->sorters[i] = gtk_custom_sorter_new (mesh_ftb_list_model_compare, &view->sort, NULL);
      g_autoptr (GtkSortListModel) sorted = gtk_sort_list_model_new (G_LIST_MODEL (g_object_ref (view->rows[i])),
                                                                     GTK_SORTER (g_object_ref (view->sorters[i])));
      view->panes[i] = mesh_pack_catalog_controls_new (G_LIST_MODEL (sorted), session, cache, "LegacyFTB::Page|", "FTBPacks", FALSE, TRUE);
      gtk_stack_add_titled (view->tabs, view->panes[i].widget, ids[i], g_dpgettext2 (GETTEXT_PACKAGE, "LegacyFTB::Page|", titles[i]));
      gtk_widget_set_visible (view->panes[i].header, i == MESH_FTB_PRIVATE);
      g_signal_connect_object (view->panes[i].selection, "notify::selected-item", G_CALLBACK (selection_changed), page, 0);
      g_signal_connect_object (view->panes[i].versions, "notify::selected", G_CALLBACK (version_changed), page, 0);
    }
  GtkBox *actions = GTK_BOX (view->panes[MESH_FTB_PRIVATE].header);
  GtkWidget *add = gtk_button_new_with_label (C_ ("LegacyFTB::Page|", "Add pack"));
  view->remove = gtk_button_new_with_label (C_ ("LegacyFTB::Page|", "Remove selected pack"));
  gtk_widget_set_sensitive (view->remove, FALSE);
  gtk_box_append (actions, add);
  gtk_box_append (actions, view->remove);
  g_signal_connect_object (add, "clicked", G_CALLBACK (add_clicked), page, 0);
  g_signal_connect_object (view->remove, "clicked", G_CALLBACK (remove_clicked), page, 0);
  g_signal_connect_object (view->order, "notify::selected", G_CALLBACK (sort_changed), page, 0);
  g_signal_connect_object (view->tabs, "notify::visible-child", G_CALLBACK (tab_changed), page, 0);
  return (MeshPageSpec){ .id = "legacy_ftb", .title = C_ ("LegacyFTB::Page|", "FTB Legacy"), .help = "FTB-platform", .content = page, .opened = opened, .closed = closed };
}
