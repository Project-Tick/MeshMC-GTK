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

#include "mesh-content-download-task.h"
#include "mesh-desktop-services.h"
#include "mesh-dialogs.h"
#include "mesh-flame-api.h"
#include "mesh-mod-install-conflict-analyzer.h"
#include "mesh-mod-update-check-task.h"
#include "mesh-modrinth-api.h"
#include "mesh-settings-page.h"
#include "mesh-ui.h"
#include "mesh-version-compare.h"
#include "mesh-version-filter-data.h"
#include "mesh-version-picker.h"

typedef struct
{
  MeshInstance *instance;
  MeshModFolder *folder;
  MeshMetaIndex *metadata;
  MeshHttpCache *cache;
#ifdef MESH_MINECRAFT_HTTP
  SoupSession *session;
#endif
  GtkColumnView *table;
  GtkMultiSelection *selection;
  GtkCustomFilter *filter;
  GtkWidget *info, *toolbar;
  GtkPopover *menu;
  GSimpleActionGroup *actions;
  const gchar *id, *title, *help;
  gchar *query;
  MeshContentType type;
  gboolean supported, working, opened;
} ModFolderPage;

static ModFolderPage *
view_for (GtkWidget *page)
{
  return g_object_get_data (G_OBJECT (page), "mesh-mod-folder-page");
}

static void
free_view (gpointer data)
{
  ModFolderPage *view = data;
  if (view->opened)
    mesh_mod_folder_watch (view->folder, FALSE, NULL);
  g_clear_object (&view->metadata);
  g_clear_object (&view->cache);
  g_object_unref (view->folder);
  g_object_unref (view->instance);
  g_object_unref (view->filter);
  g_object_unref (view->selection);
  g_object_unref (view->actions);
#ifdef MESH_MINECRAFT_HTTP
  g_clear_object (&view->session);
#endif
  g_free (view->query);
  g_free (view);
}

static GtkWindow *
root_window (GtkWidget *page)
{
  GtkRoot *root = gtk_widget_get_root (page);
  return GTK_IS_WINDOW (root) ? GTK_WINDOW (root) : NULL;
}

static gboolean
editable (ModFolderPage *view)
{
  return !view->working && !mesh_instance_is_running (view->instance) && !mesh_mod_folder_is_read_only (view->folder);
}

static gboolean
contains_folded (const gchar *value, const gchar *needle)
{
  if (!value)
    return FALSE;
  g_autofree gchar *folded = g_utf8_casefold (value, -1);
  return strstr (folded, needle) != NULL;
}

static gboolean
filter_match (gpointer item, gpointer data)
{
  ModFolderPage *view = data;
  if (!view->query || !*view->query)
    return TRUE;
  MeshMod *mod = item;
  if (contains_folded (mesh_mod_name (mod), view->query))
    return TRUE;
  const MeshModDetails *details = mesh_mod_details (mod);
  if (details && contains_folded (details->description, view->query))
    return TRUE;
  for (guint i = 0; details && details->authors && details->authors[i]; ++i)
    if (contains_folded (details->authors[i], view->query))
      return TRUE;
  return FALSE;
}

static void
search_edited (GtkEditable *entry, ModFolderPage *view)
{
  g_free (view->query);
  view->query = g_utf8_casefold (gtk_editable_get_text (entry), -1);
  gtk_filter_changed (GTK_FILTER (view->filter), GTK_FILTER_CHANGE_DIFFERENT);
}

static GPtrArray *
selected (ModFolderPage *view)
{
  GPtrArray *mods = g_ptr_array_new_with_free_func (g_object_unref);
  g_autoptr (GtkBitset) rows = gtk_selection_model_get_selection (GTK_SELECTION_MODEL (view->selection));
  GtkBitsetIter iter;
  guint position;
  for (gboolean found = gtk_bitset_iter_init_first (&iter, rows, &position); found; found = gtk_bitset_iter_next (&iter, &position))
    {
      gpointer item = g_list_model_get_item (G_LIST_MODEL (view->selection), position);
      if (item)
        g_ptr_array_add (mods, item);
    }
  return mods;
}

static gint
source_position (ModFolderPage *view, MeshMod *mod)
{
  GListModel *items = mesh_mod_folder_model (view->folder);
  guint length = g_list_model_get_n_items (items);
  for (guint i = 0; i < length; ++i)
    {
      g_autoptr (MeshMod) candidate = g_list_model_get_item (items, i);
      if (mod == candidate || g_strcmp0 (mesh_mod_path (mod), mesh_mod_path (candidate)) == 0)
        return i;
    }
  return -1;
}

static gchar *
homepage (ModFolderPage *view, MeshMod *mod)
{
  const MeshModDetails *details = mesh_mod_details (mod);
  g_autofree gchar *filename = g_path_get_basename (mesh_mod_path (mod));
  g_autoptr (MeshModOrigin) origin = mesh_mod_metadata_index_get (mesh_mod_folder_metadata (view->folder), filename);
  if (origin && origin->project_id && *origin->project_id)
    {
      if (g_strcmp0 (origin->platform, "modrinth") == 0)
        return mesh_modrinth_project_page_uri (origin->project_id);
      if (g_strcmp0 (origin->platform, "curseforge") == 0)
        return mesh_curseforge_project_page_uri (origin->project_id);
    }
  const gchar *scheme = details && details->homepage ? g_uri_peek_scheme (details->homepage) : NULL;
  return scheme && (g_str_equal (scheme, "https") || g_str_equal (scheme, "http")) ? g_strdup (details->homepage) : NULL;
}

static void
enable_action (ModFolderPage *view, const gchar *name, gboolean enabled)
{
  GAction *action = g_action_map_lookup_action (G_ACTION_MAP (view->actions), name);
  if (action)
    g_simple_action_set_enabled (G_SIMPLE_ACTION (action), enabled);
}

static void
update_actions (GtkWidget *page)
{
  ModFolderPage *view = view_for (page);
  g_autoptr (GPtrArray) mods = selected (view);
  gboolean modify = editable (view), any = mods->len > 0;
  gboolean single = mods->len == 1;
  g_autofree gchar *url = single ? homepage (view, mods->pdata[0]) : NULL;
  enable_action (view, "add", modify);
  enable_action (view, "remove", modify && any);
  enable_action (view, "enable", modify && any);
  enable_action (view, "disable", modify && any);
  enable_action (view, "reset", modify && any);
  enable_action (view, "home", url != NULL);
#ifdef MESH_MINECRAFT_HTTP
  gboolean download = modify && view->supported && view->session;
  enable_action (view, "download", download);
  enable_action (view, "change", download && single);
  enable_action (view, "update", download);
  enable_action (view, "verify", download && view->type == MESH_CONTENT_MOD);
#endif
  mesh_mc_mod_info_frame_update (view->info, any ? mods->pdata[0] : NULL);
}

static void
selection_changed (GtkSelectionModel *selection, guint position, guint count, GtkWidget *page)
{
  (void) selection;
  (void) position;
  (void) count;
  update_actions (page);
}

static void
running_changed (MeshInstance *instance, gboolean running, GtkWidget *page)
{
  (void) instance;
  (void) running;
  update_actions (page);
}

static void
local_error (GtkWidget *page, const GError *error)
{
  if (error && gtk_widget_get_root (page))
    mesh_custom_message_box_show (page, _ ("Error"), error->message);
}

static void
file_picked (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (GtkWidget) page = data;
  ModFolderPage *view = view_for (page);
  g_autoptr (GListModel) files = gtk_file_dialog_open_multiple_finish (GTK_FILE_DIALOG (source), result, NULL);
  if (!files || !editable (view) || !gtk_widget_get_root (page))
    return;
  for (guint i = 0; i < g_list_model_get_n_items (files); ++i)
    {
      g_autoptr (GFile) file = g_list_model_get_item (files, i);
      g_autofree gchar *path = g_file_get_path (file);
      g_autoptr (GError) error = NULL;
      if (path && !mesh_mod_folder_install (view->folder, path, &error))
        local_error (page, error);
    }
}

static void
add_files (GSimpleAction *action, GVariant *parameter, gpointer data)
{
  (void) action;
  (void) parameter;
  GtkWidget *page = data;
  ModFolderPage *view = view_for (page);
  g_autoptr (GtkFileDialog) picker = gtk_file_dialog_new ();
  g_autofree gchar *title = mesh_format (C_ ("ModFolderPage|", "Select %1"), (const gchar *[]){ view->title, NULL });
  gtk_file_dialog_set_title (picker, title);
  g_autofree gchar *directory = setting_string (page_settings (page), "CentralModsDir");
  if (*directory)
    {
      g_autoptr (GFile) initial = g_file_new_for_path (directory);
      gtk_file_dialog_set_initial_folder (picker, initial);
    }
  g_autoptr (GtkFileFilter) filter = gtk_file_filter_new ();
  gtk_file_filter_set_name (filter, view->title);
  gtk_file_filter_add_suffix (filter, "zip");
  if (view->type != MESH_CONTENT_DATA_PACK)
    gtk_file_filter_add_suffix (filter, "jar");
  g_autoptr (GListStore) filters = g_list_store_new (GTK_TYPE_FILE_FILTER);
  g_list_store_append (filters, filter);
  gtk_file_dialog_set_filters (picker, G_LIST_MODEL (filters));
  gtk_file_dialog_set_default_filter (picker, filter);
  gtk_file_dialog_open_multiple (picker, root_window (page), NULL, file_picked, g_object_ref (page));
}

static gboolean
files_dropped (GtkDropTarget *target, const GValue *value, gdouble x, gdouble y, GtkWidget *page)
{
  (void) target;
  (void) x;
  (void) y;
  ModFolderPage *view = view_for (page);
  if (!editable (view))
    return FALSE;
  GdkFileList *files = g_value_get_boxed (value);
  g_autoptr (GError) error = NULL;
  gboolean ok = mesh_mod_folder_import_files (view->folder, gdk_file_list_get_files (files), &error);
  local_error (page, error);
  return ok;
}

static void
apply_selection (GtkWidget *page, const gchar *action)
{
  ModFolderPage *view = view_for (page);
  if (!editable (view))
    return;
  g_autoptr (GPtrArray) mods = selected (view);
  for (guint i = 0; i < mods->len; ++i)
    {
      MeshMod *mod = mods->pdata[i];
      gint position = source_position (view, mod);
      if (position < 0)
        continue;
      g_autoptr (GError) error = NULL;
      if (g_str_equal (action, "remove"))
        mesh_mod_folder_delete (view->folder, position, &error);
      else
        {
          gboolean enabled = g_str_equal (action, "toggle") ? !mesh_mod_enabled (mod) : g_str_equal (action, "enable");
          if (mesh_mod_enabled (mod) != enabled)
            mesh_mod_folder_set_enabled (view->folder, position, enabled, &error);
        }
      local_error (page, error);
    }
  update_actions (page);
}

static void
modify_files (GSimpleAction *action, GVariant *parameter, gpointer data)
{
  (void) parameter;
  apply_selection (data, g_action_get_name (G_ACTION (action)));
}

static void
activated (GtkColumnView *table, guint position, GtkWidget *page)
{
  (void) table;
  GtkSelectionModel *model = GTK_SELECTION_MODEL (view_for (page)->selection);
  if (!gtk_selection_model_is_selected (model, position))
    gtk_selection_model_select_item (model, position, TRUE);
  apply_selection (page, "toggle");
}

static void
open_directory (GSimpleAction *action, GVariant *parameter, gpointer data)
{
  (void) parameter;
  GtkWidget *page = data;
  ModFolderPage *view = view_for (page);
  const gchar *path = g_str_equal (g_action_get_name (G_ACTION (action)), "configs") ? mesh_instance_path (view->instance, MESH_INSTANCE_CONFIG_ROOT) : mesh_mod_folder_directory (view->folder);
  g_autoptr (GError) error = NULL;
  if (path && !mesh_desktop_open_directory (path, &error))
    local_error (page, error);
}

static void
open_homepage (GSimpleAction *action, GVariant *parameter, gpointer data)
{
  (void) action;
  (void) parameter;
  GtkWidget *page = data;
  ModFolderPage *view = view_for (page);
  g_autoptr (GPtrArray) mods = selected (view);
  g_autofree gchar *url = mods->len == 1 ? homepage (view, mods->pdata[0]) : NULL;
  g_autoptr (GError) error = NULL;
  if (url && !mesh_desktop_open_uri (url, &error))
    local_error (page, error);
}

static void
free_export_item (gpointer data)
{
  MeshContentListItem *item = data;
  g_free ((gchar *) item->filename);
  g_free ((gchar *) item->url);
  g_free ((gchar *) item->version);
  g_free (item);
}

static void
export_list (GSimpleAction *action, GVariant *parameter, gpointer data)
{
  (void) action;
  (void) parameter;
  GtkWidget *page = data;
  ModFolderPage *view = view_for (page);
  g_autoptr (GPtrArray) mods = selected (view);
  if (!mods->len)
    {
      GListModel *items = mesh_mod_folder_model (view->folder);
      for (guint i = 0; i < g_list_model_get_n_items (items); ++i)
        g_ptr_array_add (mods, g_list_model_get_item (items, i));
    }
  if (!mods->len)
    return;
  g_autoptr (GPtrArray) exports = g_ptr_array_new_with_free_func (free_export_item);
  for (guint i = 0; i < mods->len; ++i)
    {
      MeshMod *mod = mods->pdata[i];
      const MeshModDetails *detail = mesh_mod_details (mod);
      gchar *filename = g_path_get_basename (mesh_mod_path (mod));
      g_autoptr (MeshModOrigin) origin = mesh_mod_metadata_index_get (mesh_mod_folder_metadata (view->folder), filename);
      const gchar *version = detail && detail->version && *detail->version ? detail->version : origin ? (origin->version_number && *origin->version_number ? origin->version_number : origin->version_id)
                                                                                                      : NULL;
      MeshContentListItem *item = g_new0 (MeshContentListItem, 1);
      *item = (MeshContentListItem){ .name = mesh_mod_name (mod), .version = g_strdup (version), .filename = filename, .mod_id = detail ? detail->id : NULL, .authors = detail ? (const gchar *const *) detail->authors : NULL, .url = homepage (view, mod) };
      g_ptr_array_add (exports, item);
    }
  g_autofree gchar *name = mesh_instance_name (view->instance);
  gtk_window_present (mesh_export_list_dialog_new (root_window (page), name, exports));
}

typedef struct
{
  GtkWidget *page;
  GPtrArray *mods;
} ResetMetadata;

static void
reset_confirmed (GObject *source, GAsyncResult *result, gpointer data)
{
  ResetMetadata *request = data;
  ModFolderPage *view = view_for (request->page);
  if (g_strcmp0 (adw_alert_dialog_choose_finish (ADW_ALERT_DIALOG (source), result), "reset") == 0 && editable (view))
    for (guint i = 0; i < request->mods->len; ++i)
      {
        MeshMod *mod = request->mods->pdata[i];
        g_autofree gchar *filename = g_path_get_basename (mesh_mod_path (mod));
        g_autoptr (GError) error = NULL;
        if (!mesh_mod_metadata_index_remove (mesh_mod_folder_metadata (view->folder), filename, &error))
          local_error (request->page, error);
      }
  update_actions (request->page);
  g_ptr_array_unref (request->mods);
  g_object_unref (request->page);
  g_free (request);
}

static void
reset_metadata (GSimpleAction *action, GVariant *parameter, gpointer data)
{
  (void) action;
  (void) parameter;
  GtkWidget *page = data;
  g_autoptr (GPtrArray) mods = selected (view_for (page));
  if (!mods->len)
    return;
  const gchar *phrase = g_dngettext (GETTEXT_PACKAGE,
                                     "Remove the recorded download source for %u selected file?",
                                     "Remove the recorded download source for %u selected files?", mods->len);
  g_autofree gchar *text = g_strdup_printf (phrase, mods->len);
  AdwAlertDialog *dialog = ADW_ALERT_DIALOG (adw_alert_dialog_new (C_ ("ModFolderPage|", "Reset Metadata"), text));
  adw_alert_dialog_add_responses (dialog, "cancel", _ ("Cancel"), "reset", _ ("Reset"), NULL);
  adw_alert_dialog_set_close_response (dialog, "cancel");
  adw_alert_dialog_set_default_response (dialog, "cancel");
  adw_alert_dialog_set_response_appearance (dialog, "reset", ADW_RESPONSE_DESTRUCTIVE);
  ResetMetadata *request = g_new0 (ResetMetadata, 1);
  request->page = g_object_ref (page);
  request->mods = g_steal_pointer (&mods);
  adw_alert_dialog_choose (dialog, page, NULL, reset_confirmed, request);
}

#ifdef MESH_MINECRAFT_HTTP
typedef struct
{
  GtkWidget *page;
  GPtrArray *selected, *manual;
  MeshDependencyResolver *resolver;
  MeshModUpdateCheck *check;
  MeshTask *profile_update;
  gchar *loader_uid;
  gboolean update, verify, change;
} DownloadFlow;

static DownloadFlow *
flow_new (GtkWidget *page)
{
  ModFolderPage *view = view_for (page);
  view->working = TRUE;
  update_actions (page);
  DownloadFlow *flow = g_new0 (DownloadFlow, 1);
  flow->page = g_object_ref (page);
  return flow;
}

static void
flow_free (DownloadFlow *flow)
{
  view_for (flow->page)->working = FALSE;
  update_actions (flow->page);
  g_object_unref (flow->page);
  g_clear_pointer (&flow->selected, g_ptr_array_unref);
  g_clear_pointer (&flow->manual, g_ptr_array_unref);
  g_clear_object (&flow->check);
  g_clear_object (&flow->profile_update);
  g_clear_object (&flow->resolver);
  g_free (flow->loader_uid);
  g_free (flow);
}

static gboolean
flow_active (DownloadFlow *flow)
{
  return gtk_widget_get_root (flow->page) && !mesh_instance_is_running (view_for (flow->page)->instance);
}

static MeshPackProfile *
profile_for (ModFolderPage *view)
{
  return mesh_minecraft_instance_profile (MESH_MINECRAFT_INSTANCE (view->instance));
}

static gchar *
game_version (ModFolderPage *view)
{
  g_autoptr (MeshComponent) game = mesh_pack_profile_lookup (profile_for (view), "net.minecraft");
  return g_strdup (game ? mesh_component_version (game) : "");
}

static void
download_error (DownloadFlow *flow, const GError *error)
{
  if (!error || g_error_matches (error, G_IO_ERROR, G_IO_ERROR_CANCELLED) || !flow_active (flow))
    return;
  g_autofree gchar *message = mesh_format (flow->update ? C_ ("ModFolderPage|", "Some updates failed to download: %1") : C_ ("ModFolderPage|", "Some files failed to download: %1"), (const gchar *[]){ error->message, NULL });
  mesh_custom_message_box_show (flow->page, (flow->update ? C_ ("ModFolderPage|", "Update Failed") : C_ ("ModFolderPage|", "Download Failed")), message);
}

static void
manual_installed (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) source;
  DownloadFlow *flow = data;
  g_autoptr (GError) error = NULL;
  if (!mesh_progress_dialog_run_finish (result, &error))
    download_error (flow, error);
  flow_free (flow);
}

static void
manual_found (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) source;
  DownloadFlow *flow = data;
  ModFolderPage *view = view_for (flow->page);
  g_autoptr (GError) error = NULL;
  g_autoptr (GPtrArray) files = mesh_blocked_mods_dialog_finish (result, &error);
  if (!files || !flow_active (flow))
    {
      download_error (flow, error);
      flow_free (flow);
      return;
    }
  g_autoptr (GHashTable) local = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, g_object_unref);
  for (guint i = 0; i < files->len; ++i)
    {
      GFile *file = files->pdata[i];
      MeshDownloadItem *item = flow->manual->pdata[i];
      g_hash_table_insert (local, g_strdup (item->origin->filename), g_object_ref (file));
    }
  g_autoptr (MeshTask) task = mesh_content_download_task_new_manual (view->session, view->folder, flow->manual, local);
  mesh_progress_dialog_run_async (flow->page, task, C_ ("ModFolderPage|", "Abort"), NULL, manual_installed, flow);
}

static void
offer_manual (DownloadFlow *flow)
{
  if (!flow->manual->len || !flow_active (flow))
    {
      flow_free (flow);
      return;
    }
  g_autoptr (GArray) blocked = g_array_new (FALSE, FALSE, sizeof (MeshBlockedMod));
  for (guint i = 0; i < flow->manual->len; ++i)
    {
      MeshDownloadItem *item = flow->manual->pdata[i];
      MeshModOrigin *origin = item->origin;
      MeshBlockedMod row = { origin->filename, origin->project_id, origin->version_id };
      g_array_append_val (blocked, row);
    }
  mesh_blocked_mods_dialog_choose (flow->page, C_ ("ModFolderPage|", "Restricted Downloads"),
                                   C_ ("ModFolderPage|", "The authors of these files have blocked downloads outside the CurseForge website, and fetching them through it did not work.\nClick Download next to each one to open its page in your browser. Once the files are in your Downloads folder, click Continue and they will be copied into place."),
                                   (const MeshBlockedMod *) blocked->data, blocked->len, NULL, NULL, manual_found, flow);
}

static void
download_finished (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) source;
  DownloadFlow *flow = data;
  g_autoptr (GError) error = NULL;
  if (!mesh_progress_dialog_run_finish (result, &error))
    download_error (flow, error);
  if (g_error_matches (error, G_IO_ERROR, G_IO_ERROR_CANCELLED))
    flow_free (flow);
  else
    offer_manual (flow);
}

static void
download_plan (DownloadFlow *flow, GPtrArray *plan)
{
  if (!flow_active (flow))
    {
      flow_free (flow);
      return;
    }
  ModFolderPage *view = view_for (flow->page);
  g_autoptr (GPtrArray) online = g_ptr_array_new ();
  flow->manual = g_ptr_array_new_with_free_func ((GDestroyNotify) mesh_download_item_free);
  for (guint i = 0; i < plan->len; ++i)
    {
      MeshDownloadItem *item = plan->pdata[i];
      if (item->browser_download_only)
        g_ptr_array_add (flow->manual, mesh_download_item_copy (item));
      else
        g_ptr_array_add (online, item);
    }
  if (online->len)
    {
      g_autoptr (MeshTask) task = mesh_content_download_task_new (view->session, view->folder, online);
      mesh_progress_dialog_run_async (flow->page, task, C_ ("ModFolderPage|", "Abort"), NULL, download_finished, flow);
    }
  else
    offer_manual (flow);
}

static void
summary_answered (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) source;
  DownloadFlow *flow = data;
  g_autoptr (GPtrArray) selected = mesh_download_summary_dialog_finish (result, NULL);
  if (!selected || !flow_active (flow))
    {
      flow_free (flow);
      return;
    }
  ModFolderPage *view = view_for (flow->page);
  g_autoptr (GPtrArray) decisions = mesh_mod_install_analyze (selected, mesh_mod_folder_metadata (view->folder));
  g_autoptr (GPtrArray) plan = mesh_mod_install_plan (decisions);
  if (!plan->len)
    {
      mesh_custom_message_box_show (flow->page, C_ ("ModFolderPage|", "Nothing to do"),
                                    C_ ("ModFolderPage|", "Every selected mod (and its dependencies) is already installed at the requested version."));
      flow_free (flow);
    }
  else
    download_plan (flow, plan);
}

static void
show_summary (DownloadFlow *flow, const GPtrArray *dependencies)
{
  ModFolderPage *view = view_for (flow->page);
  if (!flow_active (flow))
    {
      flow_free (flow);
      return;
    }
  if (flow->verify && (!dependencies || !dependencies->len))
    {
      mesh_custom_message_box_show (flow->page, C_ ("ModFolderPage|", "Verify Dependencies"),
                                    C_ ("ModFolderPage|", "Every dependency of the installed mods is present."));
      flow_free (flow);
      return;
    }
  mesh_download_summary_dialog_choose (flow->page, flow->verify ? NULL : flow->selected,
                                       dependencies, view->type, NULL, summary_answered, flow);
}

static void
resolved (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) source;
  DownloadFlow *flow = data;
  g_autoptr (GError) error = NULL;
  gboolean success = mesh_progress_dialog_run_finish (result, &error);
  const GPtrArray *dependencies = mesh_dependency_resolver_results (flow->resolver);
  if (flow->verify && !success && !dependencies->len)
    {
      if (!g_error_matches (error, G_IO_ERROR, G_IO_ERROR_CANCELLED))
        local_error (flow->page, error);
      flow_free (flow);
      return;
    }
  show_summary (flow, dependencies);
}

static void
resolve (DownloadFlow *flow)
{
  ModFolderPage *view = view_for (flow->page);
  if (view->type == MESH_CONTENT_MOD)
    {
      g_autofree gchar *version = game_version (view);
      flow->resolver = mesh_dependency_resolver_new (flow->selected, mesh_mod_folder_metadata (view->folder),
                                                     version, mesh_instance_mod_loader (profile_for (view)));
      mesh_progress_dialog_run_async (flow->page, MESH_TASK (flow->resolver), C_ ("ModFolderPage|", "Abort"), NULL, resolved, flow);
    }
  else
    show_summary (flow, NULL);
}

static void
browse_done (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) source;
  DownloadFlow *flow = data;
  flow->selected = mesh_download_content_dialog_finish (result, NULL);
  if (flow->selected && flow->selected->len && flow_active (flow))
    resolve (flow);
  else
    flow_free (flow);
}

static void
browse_content (DownloadFlow *flow)
{
  ModFolderPage *view = view_for (flow->page);
  MeshModMetadataIndex *index = mesh_mod_folder_metadata (view->folder);
  if (flow->verify)
    {
      g_autofree gchar *version = game_version (view);
      if (!*version)
        {
          mesh_custom_message_box_show (flow->page, C_ ("ModFolderPage|", "Cannot Verify Dependencies"), C_ ("ModFolderPage|", "This instance has no Minecraft version configured."));
          flow_free (flow);
          return;
        }
      g_autoptr (GPtrArray) origins = mesh_mod_metadata_index_all (index);
      flow->selected = g_ptr_array_new_with_free_func ((GDestroyNotify) mesh_download_item_free);
      for (guint i = 0; i < origins->len; ++i)
        {
          MeshModOrigin *origin = origins->pdata[i];
          if (origin->project_id && *origin->project_id && ((origin->version_id && *origin->version_id) || (origin->sha1 && *origin->sha1)))
            {
              MeshDownloadItem item = { .origin = origin };
              g_ptr_array_add (flow->selected, mesh_download_item_copy (&item));
            }
        }
      if (flow->selected->len)
        resolve (flow);
      else
        {
          mesh_custom_message_box_show (flow->page, C_ ("ModFolderPage|", "Verify Dependencies"),
                                        C_ ("ModFolderPage|", "None of the installed mods has a recorded origin, so there is nothing to look up. Download mods through this page and their dependencies can be checked from then on."));
          flow_free (flow);
        }
      return;
    }

  g_autoptr (MeshModOrigin) origin = NULL;
  g_autofree gchar *name = NULL;
  MeshContentProvider provider = MESH_CONTENT_MODRINTH;
  if (flow->change)
    {
      g_autoptr (GPtrArray) mods = selected (view);
      if (mods->len != 1)
        {
          flow_free (flow);
          return;
        }
      MeshMod *mod = mods->pdata[0];
      g_autofree gchar *filename = g_path_get_basename (mesh_mod_path (mod));
      origin = mesh_mod_metadata_index_get (index, filename);
      name = g_strdup (mesh_mod_name (mod));
      const gchar *message = NULL;
      if (!origin || !origin->project_id || !*origin->project_id)
        message = "There is no record of where '%1' came from, so its other versions cannot be listed. Download it through this page once and the version can be changed from then on.";
      else if (g_strcmp0 (origin->platform, "curseforge") == 0)
        provider = MESH_CONTENT_CURSEFORGE;
      else if (g_strcmp0 (origin->platform, "modrinth") != 0)
        message = "'%1' was installed from a source this page cannot browse.";
      if (message)
        {
          g_autofree gchar *detail = mesh_format (g_dpgettext2 (GETTEXT_PACKAGE, "ModFolderPage|", message), (const gchar *[]){ name, NULL });
          mesh_custom_message_box_show (flow->page, C_ ("ModFolderPage|", "Cannot Change Version"), detail);
          flow_free (flow);
          return;
        }
    }
  MeshMinecraftInstance *instance = MESH_MINECRAFT_INSTANCE (view->instance);
  GtkWindow *dialog = mesh_download_content_dialog_new (root_window (flow->page), instance, page_settings (flow->page), view->type);
  mesh_content_provider_pages_add (dialog, instance, view->type, view->metadata, view->session, view->cache);
  mesh_download_content_dialog_set_installed (dialog, index);
  if (origin)
    mesh_download_content_dialog_change_version (dialog, provider, origin->project_id,
                                                 origin->name && *origin->name ? origin->name : name);
  mesh_download_content_dialog_choose (dialog, browse_done, flow);
}

static void
profile_updated (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) source;
  DownloadFlow *flow = data;
  g_autoptr (GError) error = NULL;
  if (mesh_progress_dialog_run_finish (result, &error) && flow_active (flow))
    browse_content (flow);
  else
    {
      local_error (flow->page, error);
      flow_free (flow);
    }
}

static void
loader_version_answered (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) source;
  DownloadFlow *flow = data;
  g_autoptr (MeshBaseVersion) version = mesh_version_select_dialog_finish (result, NULL);
  if (!version || !flow_active (flow))
    {
      flow_free (flow);
      return;
    }
  ModFolderPage *view = view_for (flow->page);
  MeshPackProfile *profile = profile_for (view);
  g_autoptr (GError) error = NULL;
  if (!mesh_pack_profile_set_version (profile, flow->loader_uid, mesh_base_version_descriptor (version), FALSE, &error) ||
      !mesh_pack_profile_set_enabled (profile, flow->loader_uid, TRUE, &error))
    {
      local_error (flow->page, error);
      flow_free (flow);
      return;
    }
  flow->profile_update = mesh_pack_profile_create_update (profile, MESH_NET_ONLINE, TRUE);
  mesh_progress_dialog_run_async (flow->page, flow->profile_update, C_ ("ModFolderPage|", "Abort"), NULL, profile_updated, flow);
}

static void
loader_answered (GObject *source, GAsyncResult *result, gpointer data)
{
  DownloadFlow *flow = data;
  AdwAlertDialog *dialog = ADW_ALERT_DIALOG (source);
  const gchar *response = adw_alert_dialog_choose_finish (dialog, result);
  if (g_strcmp0 (response, "install") != 0 || !flow_active (flow))
    {
      flow_free (flow);
      return;
    }
  ModFolderPage *view = view_for (flow->page);
  GtkDropDown *types = GTK_DROP_DOWN (adw_alert_dialog_get_extra_child (dialog));
  guint which = gtk_drop_down_get_selected (types);
  const gchar *const ids[] = { "net.minecraftforge", "net.neoforged", "net.fabricmc.fabric-loader", "org.quiltmc.quilt-loader" };
  if (which >= G_N_ELEMENTS (ids) || !view->metadata)
    {
      flow_free (flow);
      return;
    }
  flow->loader_uid = g_strdup (ids[which]);
  g_autoptr (MeshMetaVersionList) versions = mesh_meta_index_get (view->metadata, flow->loader_uid);
  g_autoptr (MeshVersionProxy) proxy = mesh_meta_version_list_proxy (versions);
  g_autofree gchar *mc = game_version (view);
  if (which < 2)
    mesh_version_proxy_set_filter (proxy, MESH_VERSION_PARENT, mesh_filter_new_exact (mc));
  GtkStringObject *label = gtk_drop_down_get_selected_item (types);
  g_autofree gchar *title = mesh_format (C_ ("ModFolderPage|", "Select %1 version"), (const gchar *[]){ gtk_string_object_get_string (label), NULL });
  g_autoptr (MeshComponent) old = mesh_pack_profile_lookup (profile_for (view), flow->loader_uid);
  const MeshVersionDialogOptions options = { .title = title, .current = old ? mesh_component_version (old) : NULL, .expand_column = -1 };
  mesh_version_select_dialog_choose (flow->page, MESH_VERSION_LIST (versions), proxy, &options, NULL, loader_version_answered, flow);
}

static void
offer_loader (DownloadFlow *flow)
{
  ModFolderPage *view = view_for (flow->page);
  const gchar *loader = mesh_instance_mod_loader (profile_for (view));
  if (view->type != MESH_CONTENT_MOD || (loader && *loader))
    {
      browse_content (flow);
      return;
    }
  if (!view->metadata)
    {
      mesh_custom_message_box_show (flow->page, C_ ("ModFolderPage|", "No Mod Loader"), C_ ("ModFolderPage|", "Could not read this instance's components."));
      flow_free (flow);
      return;
    }
  AdwAlertDialog *dialog = ADW_ALERT_DIALOG (adw_alert_dialog_new (C_ ("ModFolderPage|", "Install a Mod Loader"),
                                                                   C_ ("ModFolderPage|", "Choose a mod loader to install for this instance.")));
  GtkWidget *types = gtk_drop_down_new_from_strings ((const gchar *[]){ "Forge", "NeoForge", "Fabric", "Quilt", NULL });
  adw_alert_dialog_set_extra_child (dialog, types);
  adw_dialog_set_focus (ADW_DIALOG (dialog), types);
  adw_alert_dialog_add_responses (dialog, "cancel", _ ("Cancel"), "install", _ ("Continue"), NULL);
  adw_alert_dialog_set_close_response (dialog, "cancel");
  adw_alert_dialog_set_default_response (dialog, "install");
  adw_alert_dialog_set_response_appearance (dialog, "install", ADW_RESPONSE_SUGGESTED);
  adw_alert_dialog_choose (dialog, flow->page, NULL, loader_answered, flow);
}

static void
download_action (GSimpleAction *action, GVariant *parameter, gpointer data)
{
  (void) parameter;
  DownloadFlow *flow = flow_new (data);
  const gchar *name = g_action_get_name (G_ACTION (action));
  flow->verify = g_str_equal (name, "verify");
  flow->change = g_str_equal (name, "change");
  offer_loader (flow);
}

static void
updates_answered (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) source;
  DownloadFlow *flow = data;
  g_autoptr (GPtrArray) plan = mesh_mod_update_dialog_finish (result, NULL);
  if (plan && plan->len)
    download_plan (flow, plan);
  else
    flow_free (flow);
}

static void
updates_checked (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) source;
  DownloadFlow *flow = data;
  mesh_progress_dialog_run_finish (result, NULL);
  if (!flow_active (flow))
    {
      flow_free (flow);
      return;
    }
  ModFolderPage *view = view_for (flow->page);
  mesh_mod_update_dialog_choose (flow->page, mesh_mod_update_check_results (flow->check),
                                 mesh_mod_folder_metadata (view->folder), NULL, updates_answered, flow);
}

static void
check_updates (GSimpleAction *action, GVariant *parameter, gpointer data)
{
  (void) action;
  (void) parameter;
  GtkWidget *page = data;
  ModFolderPage *view = view_for (page);
  g_autofree gchar *version = game_version (view);
  if (!*version)
    {
      mesh_custom_message_box_show (page, C_ ("ModFolderPage|", "Cannot Check Updates"), C_ ("ModFolderPage|", "This instance has no Minecraft version configured."));
      return;
    }
  DownloadFlow *flow = flow_new (page);
  flow->update = TRUE;
  flow->check = mesh_mod_update_check_new (view->session, mesh_mod_folder_metadata (view->folder), view->type,
                                           version, mesh_instance_mod_loader (profile_for (view)));
  mesh_progress_dialog_run_async (page, MESH_TASK (flow->check), C_ ("ModFolderPage|", "Abort"), NULL, updates_checked, flow);
}
#endif

static gboolean
visible (GtkWidget *page)
{
  ModFolderPage *view = view_for (page);
  if (g_str_equal (view->id, "coremods") && MESH_IS_MINECRAFT_INSTANCE (view->instance))
    {
      MeshPackProfile *profile = mesh_minecraft_instance_profile (MESH_MINECRAFT_INSTANCE (view->instance));
      g_autoptr (MeshComponent) forge = mesh_pack_profile_lookup (profile, "net.minecraftforge");
      g_autoptr (MeshComponent) minecraft = mesh_pack_profile_lookup (profile, "net.minecraft");
      MeshVersionFile *patch = minecraft ? mesh_component_patch (minecraft) : NULL;
      g_autoptr (GDateTime) released = patch ? mesh_version_file_time (patch, "releaseTime") : NULL;
      g_autoptr (GDateTime) limit = mesh_minecraft_version_date (MESH_MINECRAFT_LEGACY_CUTOFF);
      return forge && released && g_date_time_compare (released, limit) < 0;
    }
  if (g_str_equal (view->id, "resourcepacks") || g_str_equal (view->id, "texturepacks"))
    {
      g_auto (GStrv) traits = mesh_instance_traits (view->instance);
      gboolean texture = g_strv_contains ((const gchar *const *) traits, "texturepacks");
      return g_str_equal (view->id, "texturepacks") ? texture : !texture && !g_strv_contains ((const gchar *const *) traits, "no-texturepacks");
    }
  return TRUE;
}

static void
folder_reloaded (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (GtkWidget) page = data;
  g_autoptr (GError) error = NULL;
  if (!mesh_mod_folder_reload_finish (MESH_MOD_FOLDER (source), result, &error) && gtk_widget_get_root (page))
    local_error (page, error);
}

static void
opened (GtkWidget *page)
{
  ModFolderPage *view = view_for (page);
  view->opened = TRUE;
  g_autoptr (GError) error = NULL;
  if (!mesh_mod_folder_watch (view->folder, TRUE, &error))
    {
      local_error (page, error);
      return;
    }
  mesh_mod_folder_reload_async (view->folder, NULL, folder_reloaded, g_object_ref (page));
  update_actions (page);
}

static void
closed (GtkWidget *page)
{
  ModFolderPage *view = view_for (page);
  view->opened = FALSE;
  mesh_mod_folder_watch (view->folder, FALSE, NULL);
  if (view->menu)
    gtk_popover_popdown (view->menu);
}

enum
{
  COLUMN_ACTIVE,
  COLUMN_NAME,
  COLUMN_VERSION,
  COLUMN_FILENAME
};

static const gchar *
column_text (MeshMod *mod, guint column)
{
  const MeshModDetails *details = mesh_mod_details (mod);
  if (column == COLUMN_NAME)
    return mesh_mod_name (mod);
  if (column == COLUMN_VERSION)
    return details && details->version ? details->version : "";
  if (column == COLUMN_FILENAME)
    return mesh_mod_id (mod);
  return "";
}

static const gchar *
without_article (const gchar *name)
{
  return g_ascii_strncasecmp (name, "The ", 4) == 0 || g_ascii_strncasecmp (name, "Teh ", 4) == 0 ? name + 4 : name;
}

static gint
compare_column (gconstpointer a, gconstpointer b, gpointer data)
{
  guint column = GPOINTER_TO_UINT (data);
  MeshMod *left = (MeshMod *) a, *right = (MeshMod *) b;
  if (column == COLUMN_ACTIVE && mesh_mod_enabled (left) != mesh_mod_enabled (right))
    return mesh_mod_enabled (left) ? -1 : 1;
  if (column == COLUMN_VERSION)
    return mesh_version_compare (column_text (left, column), column_text (right, column));
  if (column == COLUMN_ACTIVE)
    column = COLUMN_NAME;
  const gchar *l = column_text (left, column), *r = column_text (right, column);
  if (column == COLUMN_NAME)
    {
      l = without_article (l);
      r = without_article (r);
    }
  g_autofree gchar *folded_left = g_utf8_casefold (l, -1);
  g_autofree gchar *folded_right = g_utf8_casefold (r, -1);
  gint order = g_utf8_collate (folded_left, folded_right);
  return order == 0 ? mesh_version_compare (column_text (left, COLUMN_VERSION), column_text (right, COLUMN_VERSION)) : order;
}

static void
checkbox_changed (GtkCheckButton *check, GtkListItem *item)
{
  if (g_object_get_data (G_OBJECT (item), "mesh-mod-binding"))
    return;
  GtkWidget *page = g_object_get_data (G_OBJECT (item), "mesh-mod-page");
  MeshMod *mod = gtk_list_item_get_item (item);
  if (!mod || !page)
    return;
  ModFolderPage *view = view_for (page);
  gboolean before = mesh_mod_enabled (mod);
  gboolean after = gtk_check_button_get_active (check);
  if (before == after)
    return;
  gint position = source_position (view, mod);
  g_autoptr (GError) error = NULL;
  if (!editable (view) || position < 0 || !mesh_mod_folder_set_enabled (view->folder, position, after, &error))
    {
      g_object_set_data (G_OBJECT (item), "mesh-mod-binding", GINT_TO_POINTER (1));
      gtk_check_button_set_active (check, before);
      g_object_set_data (G_OBJECT (item), "mesh-mod-binding", NULL);
      local_error (page, error);
    }
}

static void
column_setup (GtkSignalListItemFactory *factory, GtkListItem *item, gpointer data)
{
  guint column = GPOINTER_TO_UINT (data);
  GtkWidget *cell;
  if (column == COLUMN_ACTIVE)
    {
      cell = gtk_check_button_new ();
      gtk_widget_set_halign (cell, GTK_ALIGN_CENTER);
      gtk_accessible_update_property (GTK_ACCESSIBLE (cell), GTK_ACCESSIBLE_PROPERTY_LABEL, C_ ("ModFolderPage|", "Enabled"), -1);
      g_object_set_data (G_OBJECT (item), "mesh-mod-page", g_object_get_data (G_OBJECT (factory), "mesh-mod-page"));
      g_signal_connect_object (cell, "toggled", G_CALLBACK (checkbox_changed), item, 0);
    }
  else
    {
      cell = gtk_label_new (NULL);
      gtk_label_set_xalign (GTK_LABEL (cell), 0);
      gtk_label_set_ellipsize (GTK_LABEL (cell), PANGO_ELLIPSIZE_END);
    }
  g_object_set_data (G_OBJECT (cell), "mesh-mod-cell", item);
  gtk_list_item_set_child (item, cell);
}

static void
column_bind (GtkSignalListItemFactory *factory, GtkListItem *item, gpointer data)
{
  (void) factory;
  guint column = GPOINTER_TO_UINT (data);
  MeshMod *mod = gtk_list_item_get_item (item);
  GtkWidget *cell = gtk_list_item_get_child (item);
  if (column == COLUMN_ACTIVE)
    {
      g_object_set_data (G_OBJECT (item), "mesh-mod-binding", GINT_TO_POINTER (1));
      gtk_check_button_set_active (GTK_CHECK_BUTTON (cell), mesh_mod_enabled (mod));
      g_object_set_data (G_OBJECT (item), "mesh-mod-binding", NULL);
    }
  else
    {
      const gchar *text = column_text (mod, column);
      gtk_label_set_text (GTK_LABEL (cell), text);
      gtk_widget_set_tooltip_text (cell, text);
    }
}

static void
add_column (GtkWidget *page, const gchar *title, guint field)
{
  ModFolderPage *view = view_for (page);
  GtkListItemFactory *factory = gtk_signal_list_item_factory_new ();
  g_object_set_data (G_OBJECT (factory), "mesh-mod-page", page);
  g_signal_connect (factory, "setup", G_CALLBACK (column_setup), GUINT_TO_POINTER (field));
  g_signal_connect (factory, "bind", G_CALLBACK (column_bind), GUINT_TO_POINTER (field));
  g_autoptr (GtkColumnViewColumn) column = gtk_column_view_column_new (title, factory);
  g_autoptr (GtkSorter) sorter = GTK_SORTER (gtk_custom_sorter_new (compare_column, GUINT_TO_POINTER (field), NULL));
  gtk_column_view_column_set_resizable (column, TRUE);
  gtk_column_view_column_set_expand (column, field == COLUMN_NAME);
  gtk_column_view_column_set_sorter (column, sorter);
  gtk_column_view_append_column (view->table, column);
  if (field == COLUMN_NAME)
    gtk_column_view_sort_by_column (view->table, column, GTK_SORT_ASCENDING);
}

static void
menu_closed (GtkPopover *menu, GtkWidget *page)
{
  view_for (page)->menu = NULL;
  mesh_gui_remove_closed_popover (menu);
}

static void
context_menu (GtkGestureClick *gesture, gint count, gdouble x, gdouble y, GtkWidget *page)
{
  (void) gesture;
  (void) count;
  ModFolderPage *view = view_for (page);
  if (view->menu)
    return;
  GtkWidget *table = GTK_WIDGET (view->table);
  for (GtkWidget *picked = gtk_widget_pick (table, x, y, GTK_PICK_DEFAULT);
       picked && picked != table; picked = gtk_widget_get_parent (picked))
    {
      GtkListItem *item = g_object_get_data (G_OBJECT (picked), "mesh-mod-cell");
      if (item)
        {
          guint position = gtk_list_item_get_position (item);
          GtkSelectionModel *selection = GTK_SELECTION_MODEL (view->selection);
          if (position != GTK_INVALID_LIST_POSITION && !gtk_selection_model_is_selected (selection, position))
            gtk_selection_model_select_item (selection, position, TRUE);
          break;
        }
    }
  g_autoptr (GMenuModel) model = mesh_action_bar_create_context_menu (view->toolbar);
  view->menu = GTK_POPOVER (gtk_popover_menu_new_from_model (model));
  gtk_widget_set_parent (GTK_WIDGET (view->menu), table);
  const GdkRectangle point = { (gint) x, (gint) y, 1, 1 };
  gtk_popover_set_pointing_to (view->menu, &point);
  g_signal_connect_object (view->menu, "closed", G_CALLBACK (menu_closed), page, 0);
  gtk_popover_popup (view->menu);
}

static gboolean
keyboard (GtkEventControllerKey *keys, guint key, guint code, GdkModifierType mods, GtkWidget *page)
{
  (void) keys;
  (void) code;
  (void) mods;
  if (key == GDK_KEY_Delete)
    return gtk_widget_activate_action (page, "mod-folder.remove", NULL);
  if (key == GDK_KEY_plus || key == GDK_KEY_KP_Add)
    return gtk_widget_activate_action (page, "mod-folder.add", NULL);
  return FALSE;
}

static GtkWidget *
tool (ModFolderPage *view, const gchar *label, const gchar *name, const gchar *icon, GMenuModel *menu)
{
  g_autofree gchar *action = g_strconcat ("mod-folder.", name, NULL);
  GtkWidget *button = mesh_action_bar_add_action (view->toolbar, g_dpgettext2 (GETTEXT_PACKAGE, "ModFolderPage|", label), icon, NULL, action, FALSE, menu);
  gtk_widget_set_hexpand (button, FALSE);
  return button;
}

MeshPageSpec
mesh_mod_folder_page_new (MeshInstance *instance, MeshModFolder *folder, MeshSettings *settings, const gchar *id, const gchar *title, const gchar *help, MeshContentType type, MeshMetaIndex *metadata, SoupSession *session, MeshHttpCache *cache)
{
  GtkWidget *page = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 8);
  GtkBox *list = GTK_BOX (gtk_box_new (GTK_ORIENTATION_VERTICAL, 8));
  ModFolderPage *view = g_new0 (ModFolderPage, 1);
  view->instance = g_object_ref (instance);
  view->folder = g_object_ref (folder);
  view->metadata = metadata ? g_object_ref (metadata) : NULL;
  view->cache = cache ? g_object_ref (cache) : NULL;
  view->id = id;
  view->title = title;
  view->help = help;
  view->type = type;
  view->supported = MESH_IS_MINECRAFT_INSTANCE (instance) &&
                    (g_str_equal (id, "mods") || g_str_equal (id, "resourcepacks") || g_str_equal (id, "shaderpacks") || g_str_equal (id, "datapacks"));
#ifdef MESH_MINECRAFT_HTTP
  view->session = session ? g_object_ref (session) : NULL;
#else
  (void) session;
#endif
  g_object_set_data_full (G_OBJECT (page), "mesh-mod-folder-page", view, free_view);
  page_set_settings (page, settings);
  view->actions = g_simple_action_group_new ();
  const GActionEntry entries[] = {
    { .name = "add", .activate = add_files },
    { .name = "remove", .activate = modify_files },
    { .name = "enable", .activate = modify_files },
    { .name = "disable", .activate = modify_files },
    { .name = "configs", .activate = open_directory },
    { .name = "folder", .activate = open_directory },
    { .name = "home", .activate = open_homepage },
    { .name = "export", .activate = export_list },
    { .name = "reset", .activate = reset_metadata },
#ifdef MESH_MINECRAFT_HTTP
    { .name = "download", .activate = download_action },
    { .name = "change", .activate = download_action },
    { .name = "verify", .activate = download_action },
    { .name = "update", .activate = check_updates },
#endif
  };
  g_action_map_add_action_entries (G_ACTION_MAP (view->actions), entries, G_N_ELEMENTS (entries), page);
  gtk_widget_insert_action_group (page, "mod-folder", G_ACTION_GROUP (view->actions));
  view->toolbar = mesh_action_bar_new (GTK_BOX (page), GTK_WIDGET (list), "actionsToolbar");
  mesh_action_bar_promote (view->toolbar, tool (view, NC_ ("ModFolderPage|", "Add"), "add", NULL, NULL));
#ifdef MESH_MINECRAFT_HTTP
  if (view->supported)
    {
      mesh_action_bar_promote (view->toolbar, tool (view, NC_ ("ModFolderPage|", "Download"), "download", NULL, NULL));
      g_autoptr (GMenu) menu = g_menu_new ();
      g_menu_append (menu, C_ ("ModFolderPage|", "Check for Updates"), "mod-folder.update");
      if (type == MESH_CONTENT_MOD)
        g_menu_append (menu, C_ ("ModFolderPage|", "Verify Dependencies"), "mod-folder.verify");
      g_menu_append (menu, C_ ("ModFolderPage|", "Reset Metadata"), "mod-folder.reset");
      tool (view, NC_ ("ModFolderPage|", "Check for Updates"), "update", NULL, G_MENU_MODEL (menu));
      tool (view, NC_ ("ModFolderPage|", "Change Version"), "change", NULL, NULL);
    }
#endif
  mesh_action_bar_add_separator (view->toolbar);
  tool (view, NC_ ("ModFolderPage|", "Remove"), "remove", NULL, NULL);
  tool (view, NC_ ("ModFolderPage|", "Enable"), "enable", NULL, NULL);
  tool (view, NC_ ("ModFolderPage|", "Disable"), "disable", NULL, NULL);
  if (g_str_equal (id, "mods") || g_str_equal (id, "coremods"))
    tool (view, NC_ ("ModFolderPage|", "View Configs"), "configs", NULL, NULL);
  tool (view, NC_ ("ModFolderPage|", "View Folder"), "folder", NULL, NULL);
  tool (view, NC_ ("ModFolderPage|", "View Homepage"), "home", NULL, NULL);
  tool (view, NC_ ("ModFolderPage|", "Export List"), "export", NULL, NULL);

  GtkWidget *search = gtk_search_entry_new ();
  gtk_search_entry_set_placeholder_text (GTK_SEARCH_ENTRY (search), C_ ("ModFolderPage|", "Filter:"));
  view->info = mesh_mc_mod_info_frame_new ();
  view->table = GTK_COLUMN_VIEW (gtk_column_view_new (NULL));
  view->filter = gtk_custom_filter_new (filter_match, view, NULL);
  GtkFilterListModel *filtered = gtk_filter_list_model_new (g_object_ref (mesh_mod_folder_model (folder)), GTK_FILTER (g_object_ref (view->filter)));
  GtkSortListModel *sorted = gtk_sort_list_model_new (G_LIST_MODEL (filtered), g_object_ref (gtk_column_view_get_sorter (view->table)));
  view->selection = gtk_multi_selection_new (G_LIST_MODEL (sorted));
  gtk_column_view_set_model (view->table, GTK_SELECTION_MODEL (view->selection));
  add_column (page, "", COLUMN_ACTIVE);
  add_column (page, C_ ("ModFolderPage|", "Name"), COLUMN_NAME);
  add_column (page, C_ ("ModFolderPage|", "Version"), COLUMN_VERSION);
  add_column (page, C_ ("ModFolderPage|", "File name"), COLUMN_FILENAME);
  GtkWidget *scroller = gtk_scrolled_window_new ();
  gtk_widget_set_vexpand (scroller, TRUE);
  gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (scroller), GTK_WIDGET (view->table));
  gtk_box_append (list, scroller);
  gtk_box_append (list, view->info);
  gtk_box_append (list, search);

  g_signal_connect (search, "search-changed", G_CALLBACK (search_edited), view);
  g_signal_connect_object (view->selection, "selection-changed", G_CALLBACK (selection_changed), page, 0);
  g_signal_connect_object (view->table, "activate", G_CALLBACK (activated), page, 0);
  g_signal_connect_object (instance, "running-status-changed", G_CALLBACK (running_changed), page, 0);
  GtkDropTarget *drop = gtk_drop_target_new (GDK_TYPE_FILE_LIST, GDK_ACTION_COPY);
  g_signal_connect_object (drop, "drop", G_CALLBACK (files_dropped), page, 0);
  gtk_widget_add_controller (scroller, GTK_EVENT_CONTROLLER (drop));
  GtkGesture *click = gtk_gesture_click_new ();
  gtk_gesture_single_set_button (GTK_GESTURE_SINGLE (click), GDK_BUTTON_SECONDARY);
  g_signal_connect_object (click, "pressed", G_CALLBACK (context_menu), page, 0);
  gtk_widget_add_controller (GTK_WIDGET (view->table), GTK_EVENT_CONTROLLER (click));
  GtkEventController *keys = gtk_event_controller_key_new ();
  g_signal_connect_object (keys, "key-pressed", G_CALLBACK (keyboard), page, 0);
  gtk_widget_add_controller (GTK_WIDGET (view->table), keys);
  update_actions (page);
  return (MeshPageSpec){ .id = id, .title = title, .help = help, .content = page, .should_display = visible, .opened = opened, .closed = closed };
}
