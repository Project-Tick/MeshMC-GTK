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
#include "mesh-desktop-services.h"
#include "mesh-dialogs.h"
#include "mesh-flame-api.h"
#include "mesh-instance-import-task.h"
#include "mesh-managed-pack-versions.h"
#include "mesh-modrinth-api.h"
#include "mesh-modrinth-content-model.h"
#include "mesh-pack-contents.h"
#include "mesh-pages.h"

#ifdef MESH_MINECRAFT_HTTP
#include "mesh-download.h"
#endif

typedef struct
{
  MeshInstance *instance;
  MeshInstanceList *instances;
#ifdef MESH_MINECRAFT_HTTP
  SoupSession *session;
#endif
  MeshContentProvider provider;
  GtkWidget *description, *version_row, *provider_row, *selector_row, *url_row, *update, *file, *reload;
  GtkLabel *name, *current, *origin;
  GtkEditable *url;
  GtkDropDown *versions_box;
  GPtrArray *versions;
  GCancellable *versions_request, *changes_request;
  void (*updated) (GtkWidget *, gpointer);
  gpointer data;
  gboolean supported, editing, applying;
} ManagedPackPage;

typedef struct
{
  GtkWidget *page;
  gchar *source, *version, *label, *name;
  gboolean trusted;
} PackUpdate;

static ManagedPackPage *
view_for (GtkWidget *page)
{
  return g_object_get_data (G_OBJECT (page), "mesh-managed-pack");
}

static void
cancel (GCancellable **slot)
{
  if (*slot)
    g_cancellable_cancel (*slot);
  g_clear_object (slot);
}

static void
free_view (gpointer data)
{
  ManagedPackPage *view = data;
  cancel (&view->versions_request);
  cancel (&view->changes_request);
  g_clear_pointer (&view->versions, g_ptr_array_unref);
  g_object_unref (view->instance);
  g_object_unref (view->instances);
#ifdef MESH_MINECRAFT_HTTP
  g_clear_object (&view->session);
#endif
  g_free (view);
}

static void
free_update (PackUpdate *request)
{
  g_object_unref (request->page);
  g_free (request->source);
  g_free (request->version);
  g_free (request->label);
  g_free (request->name);
  g_free (request);
}

static MeshManagedPackVersion *
selected (ManagedPackPage *view)
{
  guint i = gtk_drop_down_get_selected (view->versions_box);
  return view->versions && i < view->versions->len ? view->versions->pdata[i] : NULL;
}

static gboolean
shown (GtkWidget *page)
{
  ManagedPackPage *view = view_for (page);
  return view->supported && (view->provider != MESH_CONTENT_CURSEFORGE ||
                             !mesh_instance_has_managed_pack_id (view->instance) || *mesh_build_config.curseforge_api_key);
}

static gboolean
ready (ManagedPackPage *view)
{
  return !view->applying && !mesh_instance_is_applying_pack_update (view->instance);
}

static const gchar *
provider_name (ManagedPackPage *view)
{
  return mesh_content_provider_name (view->provider);
}

static gchar *
website (ManagedPackPage *view)
{
  g_autofree gchar *id = mesh_instance_pack_field (view->instance, "PackId");
  if (view->provider == MESH_CONTENT_CURSEFORGE)
    return mesh_curseforge_project_page_uri (id);
  g_autofree gchar *slug = mesh_instance_pack_field (view->instance, "PackSlug");
  g_autofree gchar *key = g_uri_escape_string (*slug ? slug : id, NULL, FALSE);
  return g_strconcat ("https://modrinth.com/modpack/", key, NULL);
}

static void
message (ManagedPackPage *view, const gchar *text)
{
  g_autofree gchar *escaped = g_markup_escape_text (text, -1);
  g_autofree gchar *formatted = g_strdelimit (g_strdup (escaped), "\r", ' ');
  g_auto (GStrv) lines = g_strsplit (formatted, "\n", -1);
  g_autofree gchar *html = g_strjoinv ("<br>", lines);
  mesh_project_description_page_set_html (view->description, html, NULL);
}

static void
render (ManagedPackPage *view, const gchar *changelog)
{
  if (!changelog || !*changelog)
    {
      message (view, C_ ("ManagedPackPage|", "No changelog available for this version!"));
      return;
    }
  g_autofree gchar *html = view->provider == MESH_CONTENT_MODRINTH ? mesh_modrinth_render_description (changelog) : g_strdup (changelog);
  g_autofree gchar *base = website (view);
  mesh_project_description_page_set_html (view->description, html, base);
}

static void
update_buttons (ManagedPackPage *view)
{
  gboolean local = !mesh_instance_has_managed_pack_id (view->instance);
  MeshManagedPackVersion *version = selected (view);
  gboolean can_update = local || (version && version->uri && *version->uri);
  const gchar *label = can_update ? C_ ("ManagedPackPage|", "Update Pack") : view->versions_request ? C_ ("ManagedPackPage|", "Fetching versions...")
                                                                                                    : C_ ("ManagedPackPage|", "Cannot update!");
  gtk_button_set_label (GTK_BUTTON (view->update), label);
  gtk_widget_set_sensitive (view->update, ready (view) && can_update);
  gtk_widget_set_sensitive (view->file, ready (view));
}

static void
project_link (GtkWidget *widget, const gchar *link, gpointer data)
{
  (void) widget;
  (void) data;
  g_autoptr (GUri) uri = g_uri_parse (link, G_URI_FLAGS_PARSE_RELAXED, NULL);
  if (!uri)
    return;
  const gchar *query = g_uri_get_query (uri);
  const gchar *path = g_uri_get_path (uri);
  g_autoptr (GHashTable) params = query && path && g_str_has_suffix (path, "/linkout") ? g_uri_parse_params (query, -1, "&", G_URI_PARAMS_NONE, NULL) : NULL;
  const gchar *target = params ? g_hash_table_lookup (params, "remoteUrl") : link;
  const gchar *scheme = target ? g_uri_peek_scheme (target) : NULL;
  if (g_strcmp0 (scheme, "https") == 0 || g_strcmp0 (scheme, "http") == 0)
    mesh_desktop_open_uri (target, NULL);
}

#ifdef MESH_MINECRAFT_HTTP
typedef struct
{
  GWeakRef page;
  GCancellable *cancellable;
  gchar *version;
} Request;

static Request *
request_new (GtkWidget *page, GCancellable **cancel_slot, const gchar *version)
{
  Request *request = g_new0 (Request, 1);
  g_weak_ref_init (&request->page, page);
  cancel (cancel_slot);
  *cancel_slot = g_cancellable_new ();
  request->cancellable = g_object_ref (*cancel_slot);
  request->version = g_strdup (version);
  return request;
}

static void
request_free (Request *request)
{
  g_weak_ref_clear (&request->page);
  g_object_unref (request->cancellable);
  g_free (request->version);
  g_free (request);
}

G_DEFINE_AUTOPTR_CLEANUP_FUNC (Request, request_free)

static void
changelog_loaded (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (Request) request = data;
  g_autoptr (MeshNetResponse) response = mesh_net_action_run_finish (MESH_NET_ACTION (source), result, NULL);
  g_autoptr (GtkWidget) page = g_weak_ref_get (&request->page);
  if (!page)
    return;
  ManagedPackPage *view = view_for (page);
  if (view->changes_request != request->cancellable)
    return;
  g_clear_object (&view->changes_request);
  MeshManagedPackVersion *version = selected (view);
  if (!version || g_strcmp0 (version->id, request->version) != 0)
    return;
  gchar *changes = response ? mesh_managed_pack_changelog_parse (response->body, NULL) : NULL;
  if (changes)
    {
      g_free (version->changelog);
      version->changelog = changes;
      version->changelog_loaded = TRUE;
      render (view, changes);
    }
  else
    message (view, C_ ("ManagedPackPage|", "Failed to request changelog data for this modpack."));
}

static void
fetch_changes (GtkWidget *page, MeshManagedPackVersion *version)
{
  ManagedPackPage *view = view_for (page);
  g_autofree gchar *id = mesh_instance_pack_field (view->instance, "PackId");
  g_autofree gchar *uri = mesh_curseforge_changelog_uri (id, version->id);
  g_autoptr (MeshNetAction) action = mesh_curseforge_get (view->session, uri);
  Request *request = request_new (page, &view->changes_request, version->id);
  message (view, C_ ("ManagedPackPage|", "Fetching changelogs..."));
  mesh_net_action_run_async (action, request->cancellable, NULL, NULL, changelog_loaded, request);
}
#endif

static void
version_selected (GtkDropDown *combo, GParamSpec *property, GtkWidget *page)
{
  (void) combo;
  (void) property;
  ManagedPackPage *view = view_for (page);
  if (view->editing)
    return;
  cancel (&view->changes_request);
  MeshManagedPackVersion *version = selected (view);
  if (version)
    {
#ifdef MESH_MINECRAFT_HTTP
      if (view->session && view->provider == MESH_CONTENT_CURSEFORGE && !version->changelog_loaded)
        fetch_changes (page, version);
      else
#endif
        render (view, version->changelog);
    }
  update_buttons (view);
}

static void
fail_state (ManagedPackPage *view)
{
  g_autoptr (GtkStringList) labels = gtk_string_list_new ((const gchar *[]){ C_ ("ManagedPackPage|", "Failed to search for available versions."), NULL });
  view->editing = TRUE;
  gtk_drop_down_set_model (view->versions_box, G_LIST_MODEL (labels));
  view->editing = FALSE;
  message (view, C_ ("ManagedPackPage|", "Failed to request changelog data for this modpack."));
  gtk_widget_set_visible (view->reload, TRUE);
  update_buttons (view);
}

#ifdef MESH_MINECRAFT_HTTP
static void
versions_loaded (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (Request) request = data;
  g_autoptr (MeshNetResponse) response = mesh_net_action_run_finish (MESH_NET_ACTION (source), result, NULL);
  g_autoptr (GtkWidget) page = g_weak_ref_get (&request->page);
  if (!page)
    return;
  ManagedPackPage *view = view_for (page);
  if (request->cancellable != view->versions_request)
    return;
  g_clear_object (&view->versions_request);
  GPtrArray *versions = response ? mesh_managed_pack_versions_parse (view->provider, response->body, NULL) : NULL;
  if (!versions || !versions->len)
    {
      g_clear_pointer (&versions, g_ptr_array_unref);
      fail_state (view);
      return;
    }
  g_clear_pointer (&view->versions, g_ptr_array_unref);
  view->versions = versions;
  g_autofree gchar *id = mesh_instance_pack_field (view->instance, "PackId");
  g_autofree gchar *current = mesh_instance_pack_field (view->instance, "PackVersionId");
  g_autofree gchar *label = mesh_instance_pack_field (view->instance, "PackVersionLabel");
  g_autoptr (GtkStringList) labels = gtk_string_list_new (NULL);
  for (guint i = 0; i < versions->len; ++i)
    {
      MeshManagedPackVersion *version = versions->pdata[i];
      if (view->provider == MESH_CONTENT_CURSEFORGE && (!version->uri || !*version->uri))
        {
          g_free (version->uri);
          version->uri = mesh_curseforge_browser_download_uri (id, version->id);
        }
      gboolean same = (*current && g_strcmp0 (current, version->id) == 0) ||
                      (!*current && *label && (g_strcmp0 (version->version, label) == 0 || g_strcmp0 (version->name, label) == 0));
      g_autofree gchar *name = mesh_managed_pack_version_label (version);
      g_autofree gchar *marked = same ? mesh_format (C_ ("ManagedPackPage|", "%1 (Current)"), (const gchar *[]){ name, NULL }) : NULL;
      gtk_string_list_append (labels, marked ? marked : name);
    }
  view->editing = TRUE;
  gtk_drop_down_set_model (view->versions_box, G_LIST_MODEL (labels));
  gtk_drop_down_set_selected (view->versions_box, 0);
  view->editing = FALSE;
  version_selected (view->versions_box, NULL, page);
}
#endif

static void
fetch_versions (GtkWidget *page)
{
  ManagedPackPage *view = view_for (page);
  if (view->versions || view->versions_request)
    return;
#ifdef MESH_MINECRAFT_HTTP
  if (view->session)
    {
      g_autofree gchar *id = mesh_instance_pack_field (view->instance, "PackId");
      const MeshContentVersions filter = { .type = MESH_CONTENT_MOD, .project_id = id };
      g_autofree gchar *uri = view->provider == MESH_CONTENT_CURSEFORGE ? mesh_curseforge_versions_uri (&filter) : mesh_modrinth_versions_uri (&filter);
      const MeshDownloadOptions options = { .uri = uri, .flags = MESH_DOWNLOAD_NO_MIRRORS, .validation = { .has_maximum_size = TRUE, .maximum_size = 32 * 1024 * 1024 } };
      g_autoptr (MeshNetAction) action = view->provider == MESH_CONTENT_CURSEFORGE ? mesh_curseforge_get (view->session, uri) : mesh_download_new (view->session, &options);
      Request *request = request_new (page, &view->versions_request, NULL);
      message (view, C_ ("ManagedPackPage|", "Fetching changelogs..."));
      update_buttons (view);
      mesh_net_action_run_async (action, request->cancellable, NULL, NULL, versions_loaded, request);
      return;
    }
#endif
  fail_state (view);
}

static void
opened (GtkWidget *page)
{
  ManagedPackPage *view = view_for (page);
  gboolean local = !mesh_instance_has_managed_pack_id (view->instance);
  gtk_widget_set_visible (view->version_row, !local);
  gtk_widget_set_visible (view->provider_row, !local);
  gtk_widget_set_visible (view->url_row, local);
  gtk_widget_set_visible (view->selector_row, !local);
  gtk_widget_set_visible (view->reload, FALSE);
  g_autofree gchar *name = local ? mesh_instance_name (view->instance) : mesh_instance_pack_name (view->instance);
  gtk_label_set_text (view->name, name);
  if (local)
    {
      g_autofree gchar *saved = mesh_instance_pack_field (view->instance, "PackUpdateUrl");
      view->editing = TRUE;
      gtk_editable_set_text (view->url, saved);
      view->editing = FALSE;
      g_autofree gchar *text = mesh_format (C_ ("ManagedPackPage|", "This is a local modpack.\nThis can be updated either using a file in %1 format or an URL.\nDo not use a different format than the one mentioned as it may break the instance.\nMake sure you also trust the URL.\n"), (const gchar *[]){ provider_name (view), NULL });
      message (view, text);
      update_buttons (view);
      return;
    }
  g_autofree gchar *label = mesh_instance_pack_field (view->instance, "PackVersionLabel");
  g_autofree gchar *file_id = mesh_instance_pack_field (view->instance, "PackVersionId");
  g_autofree gchar *id = mesh_instance_pack_field (view->instance, "PackId");
  g_autofree gchar *link = website (view);
  g_autofree gchar *safe_link = g_markup_escape_text (link, -1);
  g_autofree gchar *safe_id = g_markup_escape_text (id, -1);
  g_autofree gchar *safe_file_id = g_markup_escape_text (file_id, -1);
  g_autofree gchar *markup = mesh_format (C_ ("ManagedPackPage|", "Website: <a href=\"%1\">%2</a>    |    Pack ID: %3    |    Version ID: %4"), (const gchar *[]){ safe_link, provider_name (view), safe_id, safe_file_id, NULL });
  gtk_label_set_text (view->current, label);
  gtk_label_set_markup (view->origin, markup);
  fetch_versions (page);
  update_buttons (view);
}

static void
reload (GtkButton *button, GtkWidget *page)
{
  (void) button;
  ManagedPackPage *view = view_for (page);
  cancel (&view->versions_request);
  cancel (&view->changes_request);
  g_clear_pointer (&view->versions, g_ptr_array_unref);
  opened (page);
}

static void
url_edited (GtkEditable *entry, GtkWidget *page)
{
  ManagedPackPage *view = view_for (page);
  if (!view->editing)
    mesh_instance_set_pack_update_url (view->instance, gtk_editable_get_text (entry), NULL);
}

static void
update_complete (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) source;
  PackUpdate *request = data;
  GtkWidget *page = request->page;
  ManagedPackPage *view = view_for (page);
  view->applying = FALSE;
  update_buttons (view);
  g_autoptr (GError) error = NULL;
  g_autofree gchar *id = mesh_gui_run_instance_task_finish (result, &error);
  if (id && gtk_widget_get_root (page))
    {
      g_autofree gchar *text = mesh_format (C_ ("ManagedPackPage|", "The instance updated to pack version %1 successfully."), (const gchar *[]){ request->label ? request->label : "", NULL });
      GtkRoot *root = gtk_widget_get_root (page);
      GtkWindow *parent = GTK_IS_WINDOW (root) ? gtk_window_get_transient_for (GTK_WINDOW (root)) : NULL;
      if (view->updated)
        view->updated (page, view->data);
      else
        reload (NULL, page);
      if (parent)
        mesh_custom_message_box_show (GTK_WIDGET (parent), C_ ("ManagedPackPage|", "Update Successful"), text);
      else if (gtk_widget_get_root (page))
        mesh_custom_message_box_show (page, C_ ("ManagedPackPage|", "Update Successful"), text);
    }
  else if (error && !g_error_matches (error, G_IO_ERROR, G_IO_ERROR_CANCELLED) && gtk_widget_get_root (page))
    mesh_custom_message_box_show (page, C_ ("ManagedPackPage|", "Error"), error->message);
  free_update (request);
}

static void
run_update (PackUpdate *request)
{
  GtkWidget *page = request->page;
  ManagedPackPage *view = view_for (page);
  if (!gtk_widget_get_root (page))
    {
      free_update (request);
      return;
    }
  const gchar *instance_id = mesh_instance_id (view->instance);
  g_autofree gchar *pack_id = mesh_instance_pack_field (view->instance, "PackId");
  g_autofree gchar *pack_name = mesh_instance_pack_name (view->instance);
  g_autofree gchar *pack_slug = mesh_instance_pack_field (view->instance, "PackSlug");
  g_autofree gchar *icon = mesh_instance_icon (view->instance);
  g_autofree gchar *icon_url = mesh_instance_pack_field (view->instance, "PackIconUrl");
  const MeshInstanceImportOptions options = {
    .source = request->source,
    .provider = mesh_content_provider_id (view->provider),
    .pack_id = pack_id,
    .pack_name = pack_name,
    .pack_slug = pack_slug,
    .icon_url = icon_url,
    .version_id = request->version,
    .version_label = request->label,
    .trusted_source = request->trusted,
    .manual_downloads = g_get_user_special_dir (G_USER_DIRECTORY_DOWNLOAD),
  };
  g_autoptr (MeshInstanceTask) task = mesh_instance_import_task_new (&options);
  const MeshInstanceTaskOptions instance_options = {
    .name = request->name,
    .group = mesh_instance_list_group (view->instances, instance_id),
    .icon = icon,
    .override_instance = instance_id,
  };
  mesh_instance_task_configure (task, &instance_options);
  view->applying = TRUE;
  update_buttons (view);
  mesh_gui_run_instance_task_async (page, view->instances, task, C_ ("ManagedPackPage|", "Update Pack"), C_ ("ManagedPackPage|", "Abort"), update_complete, request);
}

static void
rename_answered (GObject *source, GAsyncResult *result, gpointer data)
{
  PackUpdate *request = data;
  if (g_strcmp0 (adw_alert_dialog_choose_finish (ADW_ALERT_DIALOG (source), result), "yes") != 0)
    {
      g_free (request->name);
      request->name = mesh_instance_name (view_for (request->page)->instance);
    }
  run_update (request);
}

static void
offer_name (PackUpdate *request)
{
  ManagedPackPage *view = view_for (request->page);
  if (!gtk_widget_get_root (request->page) || !ready (view))
    {
      free_update (request);
      return;
    }
  request->name = mesh_instance_name (view->instance);
  g_autofree gchar *old = mesh_instance_pack_field (view->instance, "PackVersionLabel");
  if (request->label && *request->label && *old && g_strcmp0 (old, request->label) != 0 && strstr (request->name, old))
    {
      g_auto (GStrv) parts = g_strsplit (request->name, old, -1);
      gchar *new_name = g_strjoinv (request->label, parts);
      g_autofree gchar *text = mesh_format (C_ ("ManagedPackPage|", "The instance's name includes the version being replaced. Would you like to update it?\n\nOld name: %1\nNew name: %2"), (const gchar *[]){ request->name, new_name, NULL });
      g_free (request->name);
      request->name = new_name;
      AdwAlertDialog *dialog = ADW_ALERT_DIALOG (adw_alert_dialog_new (C_ ("ManagedPackPage|", "Change instance name"), text));
      adw_alert_dialog_add_responses (dialog, "no", _ ("No"), "yes", _ ("Yes"), NULL);
      adw_alert_dialog_set_close_response (dialog, "no");
      adw_alert_dialog_set_default_response (dialog, "yes");
      adw_alert_dialog_choose (dialog, request->page, NULL, rename_answered, request);
    }
  else
    run_update (request);
}

static void
contents_answered (GObject *source, GAsyncResult *result, gpointer data)
{
  PackUpdate *request = data;
  if (g_strcmp0 (adw_alert_dialog_choose_finish (ADW_ALERT_DIALOG (source), result), "yes") == 0)
    offer_name (request);
  else
    free_update (request);
}

static void
begin_update (GtkWidget *page, const gchar *source, const MeshManagedPackVersion *version)
{
  ManagedPackPage *view = view_for (page);
  if (!ready (view))
    return;
  if (mesh_instance_is_running (view->instance))
    {
      mesh_custom_message_box_show (page, C_ ("ManagedPackPage|", "Instance is running"),
                                    C_ ("ManagedPackPage|", "This instance is currently running. Close the game before updating the modpack - an update replaces the files the game has open."));
      return;
    }
  PackUpdate *request = g_new0 (PackUpdate, 1);
  request->page = g_object_ref (page);
  request->source = g_strdup (source);
  request->version = version ? g_strdup (version->id) : NULL;
  request->label = version ? g_strdup (version->version && *version->version ? version->version : version->name) : NULL;
  request->trusted = version != NULL;
  g_autoptr (GPtrArray) previous = mesh_pack_contents_read (mesh_instance_root (view->instance), NULL);
  if (previous)
    offer_name (request);
  else
    {
      AdwAlertDialog *dialog = ADW_ALERT_DIALOG (adw_alert_dialog_new (C_ ("ManagedPackPage|", "Pack file list unavailable"),
                                                                       C_ ("ManagedPackPage|", "MeshMC has no record of the old pack files. Existing files will be kept unless the new pack supplies the same path. Continue?")));
      adw_alert_dialog_add_responses (dialog, "no", _ ("No"), "yes", _ ("Yes"), NULL);
      adw_alert_dialog_set_close_response (dialog, "no");
      adw_alert_dialog_set_default_response (dialog, "no");
      adw_alert_dialog_choose (dialog, page, NULL, contents_answered, request);
    }
}

static void
update (GtkButton *button, GtkWidget *page)
{
  (void) button;
  ManagedPackPage *view = view_for (page);
  if (mesh_instance_has_managed_pack_id (view->instance))
    {
      MeshManagedPackVersion *version = selected (view);
      if (version && version->uri && *version->uri)
        begin_update (page, version->uri, version);
      return;
    }
  g_autofree gchar *typed = g_strstrip (g_strdup (gtk_editable_get_text (view->url)));
  if (!*typed)
    {
      mesh_custom_message_box_show (page, C_ ("ManagedPackPage|", "No URL"), C_ ("ManagedPackPage|", "Enter the URL of the modpack to update from, or use \"Update From File\" instead."));
      return;
    }
  g_autoptr (GUri) uri = g_uri_parse (typed, G_URI_FLAGS_NONE, NULL);
  const gchar *scheme = uri ? g_uri_get_scheme (uri) : NULL;
  if (uri && g_uri_get_host (uri) && (g_strcmp0 (scheme, "http") == 0 || g_strcmp0 (scheme, "https") == 0))
    begin_update (page, typed, NULL);
  else
    {
      g_autofree gchar *error = mesh_format (C_ ("ManagedPackPage|", "\"%1\" is not a valid http or https URL."), (const gchar *[]){ typed, NULL });
      mesh_custom_message_box_show (page, C_ ("ManagedPackPage|", "Invalid URL"), error);
    }
}

static void
file_picked (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (GtkWidget) page = data;
  g_autoptr (GFile) file = gtk_file_dialog_open_finish (GTK_FILE_DIALOG (source), result, NULL);
  g_autofree gchar *path = file ? g_file_get_path (file) : NULL;
  if (path && gtk_widget_get_root (page))
    begin_update (page, path, NULL);
}

static void
update_from_file (GtkButton *button, GtkWidget *page)
{
  (void) button;
  ManagedPackPage *view = view_for (page);
  g_autoptr (GtkFileDialog) picker = gtk_file_dialog_new ();
  gtk_file_dialog_set_title (picker, C_ ("ManagedPackPage|", "Choose update file"));
  g_autoptr (GFile) home = g_file_new_for_path (g_get_home_dir ());
  gtk_file_dialog_set_initial_folder (picker, home);
  g_autoptr (GtkFileFilter) filter = gtk_file_filter_new ();
  gtk_file_filter_set_name (filter, (view->provider == MESH_CONTENT_CURSEFORGE ? C_ ("ManagedPackPage|", "CurseForge pack") : C_ ("ManagedPackPage|", "Modrinth pack")));
  gtk_file_filter_add_suffix (filter, "zip");
  if (view->provider != MESH_CONTENT_CURSEFORGE)
    gtk_file_filter_add_suffix (filter, "mrpack");
  g_autoptr (GListStore) filters = g_list_store_new (GTK_TYPE_FILE_FILTER);
  g_list_store_append (filters, filter);
  gtk_file_dialog_set_filters (picker, G_LIST_MODEL (filters));
  gtk_file_dialog_set_default_filter (picker, filter);
  GtkRoot *root = gtk_widget_get_root (page);
  gtk_file_dialog_open (picker, GTK_IS_WINDOW (root) ? GTK_WINDOW (root) : NULL, NULL, file_picked, g_object_ref (page));
}

static GtkWidget *
info_row (GtkGrid *box, gint row, const gchar *heading, GtkLabel **value)
{
  GtkWidget *label = gtk_label_new (g_dpgettext2 (GETTEXT_PACKAGE, "ManagedPackPage|", heading));
  gtk_label_set_xalign (GTK_LABEL (label), 0);
  GtkWidget *text = gtk_label_new (NULL);
  gtk_label_set_xalign (GTK_LABEL (text), 0);
  gtk_label_set_selectable (GTK_LABEL (text), TRUE);
  gtk_label_set_wrap (GTK_LABEL (text), TRUE);
  gtk_widget_set_hexpand (text, TRUE);
  gtk_grid_attach (box, label, 0, row, 1, 1);
  gtk_grid_attach (box, text, 1, row, 1, 1);
  g_object_bind_property (text, "visible", label, "visible", G_BINDING_SYNC_CREATE);
  *value = GTK_LABEL (text);
  return text;
}

static GtkWidget *
button (AdwWrapBox *box, const gchar *title, GCallback callback, GtkWidget *page)
{
  GtkWidget *widget = gtk_button_new_with_label (g_dpgettext2 (GETTEXT_PACKAGE, "ManagedPackPage|", title));
  adw_wrap_box_append (box, widget);
  g_signal_connect_object (widget, "clicked", callback, page, 0);
  return widget;
}

MeshPageSpec
mesh_managed_pack_page_new (MeshInstance *instance, MeshInstanceList *instances, SoupSession *session, MeshHttpCache *cache, void (*updated) (GtkWidget *, gpointer), gpointer data)
{
  GtkWidget *page = gtk_scrolled_window_new ();
  GtkWidget *body = gtk_box_new (GTK_ORIENTATION_VERTICAL, 12);
  gtk_scrolled_window_set_policy (GTK_SCROLLED_WINDOW (page), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
  gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (page), body);
  ManagedPackPage *view = g_new0 (ManagedPackPage, 1);
  view->instance = g_object_ref (instance);
  view->instances = g_object_ref (instances);
#ifdef MESH_MINECRAFT_HTTP
  view->session = session ? g_object_ref (session) : NULL;
#endif
  view->updated = updated;
  view->data = data;
  g_autofree gchar *provider = mesh_instance_pack_field (instance, "PackProvider");
  g_strstrip (provider);
  view->provider = MESH_CONTENT_MODRINTH;
  if (g_ascii_strcasecmp (provider, "curseforge") == 0 || g_ascii_strcasecmp (provider, "flame") == 0)
    view->provider = MESH_CONTENT_CURSEFORGE;
  view->supported = mesh_instance_is_managed_pack (instance) &&
                    (view->provider == MESH_CONTENT_CURSEFORGE || g_ascii_strcasecmp (provider, "modrinth") == 0);
  g_object_set_data_full (G_OBJECT (page), "mesh-managed-pack", view, free_view);
  GtkWidget *heading = gtk_label_new (C_ ("ManagedPackPage|", "Pack Information"));
  gtk_widget_add_css_class (heading, "heading");
  gtk_label_set_xalign (GTK_LABEL (heading), 0);
  gtk_box_append (GTK_BOX (body), heading);
  GtkGrid *info = GTK_GRID (gtk_grid_new ());
  gtk_grid_set_column_spacing (info, 12);
  gtk_grid_set_row_spacing (info, 5);
  info_row (info, 0, NC_ ("ManagedPackPage|", "Pack Name:"), &view->name);
  view->version_row = info_row (info, 1, NC_ ("ManagedPackPage|", "Current version:"), &view->current);
  view->provider_row = info_row (info, 2, NC_ ("ManagedPackPage|", "Provider information:"), &view->origin);
  gtk_box_append (GTK_BOX (body), GTK_WIDGET (info));

  AdwWrapBox *controls = ADW_WRAP_BOX (adw_wrap_box_new ());
  adw_wrap_box_set_child_spacing (controls, 6);
  adw_wrap_box_set_line_spacing (controls, 6);
  view->selector_row = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 6);
  GtkWidget *version_label = gtk_label_new (C_ ("ManagedPackPage|", "Update to version:"));
  gtk_box_append (GTK_BOX (view->selector_row), version_label);
  view->versions_box = GTK_DROP_DOWN (gtk_drop_down_new (NULL, NULL));
  gtk_drop_down_set_enable_search (view->versions_box, TRUE);
  gtk_widget_set_hexpand (GTK_WIDGET (view->versions_box), TRUE);
  gtk_box_append (GTK_BOX (view->selector_row), GTK_WIDGET (view->versions_box));
  gtk_widget_set_hexpand (view->selector_row, TRUE);
  adw_wrap_box_append (controls, view->selector_row);
  view->url_row = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 6);
  GtkWidget *url_label = gtk_label_new (C_ ("ManagedPackPage|", "URL:"));
  gtk_box_append (GTK_BOX (view->url_row), url_label);
  view->url = GTK_EDITABLE (gtk_entry_new ());
  gtk_widget_set_hexpand (GTK_WIDGET (view->url), TRUE);
  gtk_box_append (GTK_BOX (view->url_row), GTK_WIDGET (view->url));
  gtk_widget_set_hexpand (view->url_row, TRUE);
  gtk_widget_set_visible (view->url_row, FALSE);
  adw_wrap_box_append (controls, view->url_row);
  gtk_accessible_update_relation (GTK_ACCESSIBLE (view->versions_box), GTK_ACCESSIBLE_RELATION_LABELLED_BY, version_label, NULL, -1);
  gtk_accessible_update_relation (GTK_ACCESSIBLE (view->url), GTK_ACCESSIBLE_RELATION_LABELLED_BY, url_label, NULL, -1);
  view->update = button (controls, NC_ ("ManagedPackPage|", "Fetching versions..."), G_CALLBACK (update), page);
  view->file = button (controls, NC_ ("ManagedPackPage|", "Update From File"), G_CALLBACK (update_from_file), page);
  gtk_box_append (GTK_BOX (body), GTK_WIDGET (controls));

  GtkWidget *changelog_label = gtk_label_new (C_ ("ManagedPackPage|", "Changelog"));
  gtk_widget_add_css_class (changelog_label, "heading");
  gtk_label_set_xalign (GTK_LABEL (changelog_label), 0);
  gtk_box_append (GTK_BOX (body), changelog_label);
  view->description = mesh_project_description_page_new (session, cache);
  mesh_project_description_page_set_cache_bucket (view->description, "managed-pack");
  mesh_project_description_page_set_link_handler (view->description, project_link, NULL);
  gtk_scrolled_window_set_min_content_height (GTK_SCROLLED_WINDOW (view->description), 120);
  gtk_widget_set_vexpand (view->description, TRUE);
  gtk_box_append (GTK_BOX (body), view->description);
  view->reload = gtk_button_new_with_label (C_ ("ManagedPackPage|", "Reload page"));
  gtk_widget_set_halign (view->reload, GTK_ALIGN_START);
  gtk_widget_set_visible (view->reload, FALSE);
  gtk_box_append (GTK_BOX (body), view->reload);
  g_signal_connect_object (view->reload, "clicked", G_CALLBACK (reload), page, 0);
  g_signal_connect_object (view->versions_box, "notify::selected", G_CALLBACK (version_selected), page, 0);
  g_signal_connect_object (view->url, "changed", G_CALLBACK (url_edited), page, 0);
  return (MeshPageSpec){ .id = "managed-pack", .title = provider_name (view), .help = view->provider == MESH_CONTENT_MODRINTH ? "Modrinth-Managed-Pack" : "CurseForge-Managed-Pack", .content = page, .should_display = shown, .opened = opened };
}
