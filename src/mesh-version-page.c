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
#include "mesh-settings-page.h"
#include "mesh-theme.h"
#include "mesh-ui.h"
#include "mesh-version-filter-data.h"

typedef struct
{
  const gchar *action, *uid, *icon, *button, *title, *empty, *error;
  gboolean filter_parent;
} LoaderChoice;

static const LoaderChoice loaders[] = {
  { "forge", "net.minecraftforge", "forge", NC_ ("VersionPage|", "Install Forge"), NC_ ("VersionPage|", "Select Forge version"),
    NC_ ("VersionPage|", "No Forge versions are currently available for Minecraft "), NC_ ("VersionPage|", "Couldn't load or download the Forge version lists!"), TRUE },
  { "neoforge", "net.neoforged", "neoforged", NC_ ("VersionPage|", "Install NeoForge"), NC_ ("VersionPage|", "Select NeoForge version"),
    NC_ ("VersionPage|", "No NeoForge versions are currently available for Minecraft "), NC_ ("VersionPage|", "Couldn't load or download the NeoForge version lists!"), TRUE },
  { "fabric", "net.fabricmc.fabric-loader", "fabricmc", NC_ ("VersionPage|", "Install Fabric"), NC_ ("VersionPage|", "Select Fabric Loader version"),
    NC_ ("VersionPage|", "No Fabric Loader versions are currently available."), NC_ ("VersionPage|", "Couldn't load or download the Fabric Loader version lists!"), FALSE },
  { "quilt", "org.quiltmc.quilt-loader", "quiltmc", NC_ ("VersionPage|", "Install Quilt"), NC_ ("VersionPage|", "Select Quilt Loader version"),
    NC_ ("VersionPage|", "No Quilt Loader versions are currently available."), NC_ ("VersionPage|", "Couldn't load or download the Quilt Loader version lists!"), FALSE },
  { "liteloader", "com.mumfrey.liteloader", "liteloader", NC_ ("VersionPage|", "Install LiteLoader"), NC_ ("VersionPage|", "Select LiteLoader version"),
    NC_ ("VersionPage|", "No LiteLoader versions are currently available for Minecraft "), NC_ ("VersionPage|", "Couldn't load or download the LiteLoader version lists!"), TRUE },
};

typedef struct
{
  MeshMinecraftInstance *instance;
  MeshPackProfile *profile;
  MeshMetaIndex *metadata;
  MeshAccountList *accounts;
  GtkSingleSelection *selection;
  GtkCustomFilter *filter;
  GSimpleActionGroup *actions;
  GtkWidget *toolbar, *list, *problems;
  GtkWidget *loader_buttons[G_N_ELEMENTS (loaders)], *install_mods;
  GtkPopover *menu;
  gchar *query;
  gboolean running_task;
  void (*navigate) (GtkWidget *, const gchar *, gpointer);
  gpointer data;
} VersionPage;

typedef struct
{
  GtkWidget *page;
  gchar *uid;
  gboolean replace;
} VersionRequest;

static VersionPage *
view_for (GtkWidget *page)
{
  return g_object_get_data (G_OBJECT (page), "mesh-version-page");
}

static void
free_view (gpointer data)
{
  VersionPage *view = data;
  g_object_unref (view->instance);
  g_object_unref (view->profile);
  g_clear_object (&view->metadata);
  g_clear_object (&view->accounts);
  g_object_unref (view->selection);
  g_object_unref (view->filter);
  g_object_unref (view->actions);
  g_free (view->query);
  g_free (view);
}

static void
request_free (VersionRequest *request)
{
  g_object_unref (request->page);
  g_free (request->uid);
  g_free (request);
}

static GtkWindow *
parent_window (GtkWidget *page)
{
  GtkRoot *root = gtk_widget_get_root (page);
  return GTK_IS_WINDOW (root) ? GTK_WINDOW (root) : NULL;
}

static void
report (GtkWidget *page, GError *error)
{
  if (error && gtk_widget_get_root (page) && !g_error_matches (error, G_IO_ERROR, G_IO_ERROR_CANCELLED))
    mesh_custom_message_box_show (page, C_ ("VersionPage|", "Error"), error->message);
}

static gboolean
editable (VersionPage *view)
{
  MeshInstance *instance = MESH_INSTANCE (view->instance);
  return !view->running_task && !mesh_instance_is_running (instance) && !mesh_instance_is_applying_pack_update (instance);
}

static gint
source_position (VersionPage *view, const gchar *uid)
{
  GListModel *items = mesh_pack_profile_model (view->profile);
  for (guint i = 0; i < g_list_model_get_n_items (items); ++i)
    {
      g_autoptr (MeshComponent) component = g_list_model_get_item (items, i);
      if (g_strcmp0 (mesh_component_uid (component), uid) == 0)
        return i;
    }
  return -1;
}

static void
select_uid (VersionPage *view, const gchar *uid)
{
  GListModel *model = G_LIST_MODEL (view->selection);
  for (guint i = 0; uid && i < g_list_model_get_n_items (model); ++i)
    {
      g_autoptr (MeshComponent) component = g_list_model_get_item (model, i);
      if (g_str_equal (mesh_component_uid (component), uid))
        {
          gtk_single_selection_set_selected (view->selection, i);
          return;
        }
    }
}

static void
enable (VersionPage *view, const gchar *name, gboolean enabled)
{
  GAction *action = g_action_map_lookup_action (G_ACTION_MAP (view->actions), name);
  g_simple_action_set_enabled (G_SIMPLE_ACTION (action), enabled);
}

static GDateTime *
minecraft_release (VersionPage *view, MeshComponent *minecraft)
{
  MeshVersionFile *patch = mesh_component_patch (minecraft);
  GDateTime *time = patch ? mesh_version_file_time (patch, "releaseTime") : NULL;
  if (time)
    return time;
  const gchar *version = mesh_component_version (minecraft);
  if (view->metadata && version && *version)
    {
      g_autoptr (MeshMetaVersion) metadata = mesh_meta_index_get_version (view->metadata, "net.minecraft", version);
      gint64 released = metadata ? mesh_meta_version_released (metadata) : 0;
      if (released > 0)
        return g_date_time_new_from_unix_utc (released);
    }
  // Match the existing launcher when the component has yet to be resolved.
  return g_date_time_new_now_utc ();
}

static void
controls (GtkWidget *page)
{
  VersionPage *view = view_for (page);
  gboolean modify = editable (view);
  MeshComponent *component = gtk_single_selection_get_selected_item (view->selection);
  const gchar *uid = component ? mesh_component_uid (component) : NULL;
  const gboolean important = component && mesh_component_important (component);
  const gboolean custom = component && mesh_component_custom (component);
  const gchar *requested = component ? mesh_component_requested_version (component) : NULL;
  MeshVersionFile *patch = component ? mesh_component_patch (component) : NULL;
  gint position = uid ? source_position (view, uid) : -1;
  GListModel *all = mesh_pack_profile_model (view->profile);
  gint count = g_list_model_get_n_items (all);
  enable (view, "remove", modify && component && !important);
  enable (view, "up", modify && position >= 0 && count > 1);
  enable (view, "down", modify && position >= 0 && position + 1 < count);
  enable (view, "change", modify && view->metadata && component && !custom && requested && *requested);
  enable (view, "customize", modify && patch && !custom);
  enable (view, "revert", modify && custom && requested && *requested);
  enable (view, "edit", modify && custom);
  const gchar *common[] = { "reload", "all", "empty", "jar-add", "jar-replace", "mods" };
  for (guint i = 0; i < G_N_ELEMENTS (common); ++i)
    enable (view, common[i], modify);

  g_autoptr (MeshComponent) minecraft = mesh_pack_profile_lookup (view->profile, "net.minecraft");
  g_autoptr (GDateTime) released = minecraft ? minecraft_release (view, minecraft) : NULL;
  g_autoptr (GDateTime) fabric = mesh_minecraft_version_date (MESH_MINECRAFT_FABRIC_START);
  g_autoptr (GDateTime) neo = mesh_minecraft_version_date (MESH_MINECRAFT_NEOFORGE_START);
  g_autoptr (GDateTime) lite = mesh_minecraft_version_date (MESH_MINECRAFT_LITELOADER_END);
  gboolean modern = released && g_date_time_compare (released, fabric) >= 0;
  const gboolean eligible[] = { minecraft != NULL, released && g_date_time_compare (released, neo) >= 0, modern, modern };
  for (guint i = 0; i < G_N_ELEMENTS (eligible); ++i)
    enable (view, loaders[i].action, modify && view->metadata && eligible[i] && mesh_pack_profile_can_install_loader (view->profile, loaders[i].uid));
  enable (view, "liteloader", modify && view->metadata && released && g_date_time_compare (released, lite) <= 0);

  GPtrArray *warnings = patch ? mesh_version_file_warnings (patch) : NULL;
  gtk_widget_set_visible (view->problems, warnings && warnings->len);
  if (warnings && warnings->len)
    {
      g_autofree gchar *title = mesh_format (C_ ("VersionPage|", "%1 possibly has issues."), (const gchar *[]){ mesh_component_name (component), NULL });
      g_autoptr (GString) message = g_string_new (NULL);
      for (guint i = 0; i < warnings->len; ++i)
        g_string_append_printf (message, "%s%s\n", C_ ("VersionPage|", "Warning: "), (const gchar *) warnings->pdata[i]);
      mesh_error_frame_set (view->problems, title, message->str);
    }
}

static void
selection_changed (GtkSingleSelection *selection, GParamSpec *property, GtkWidget *page)
{
  (void) selection;
  (void) property;
  controls (page);
}

static void
components_changed (GListModel *model, guint position, guint removed, guint added, GtkWidget *page)
{
  (void) model;
  (void) position;
  (void) removed;
  (void) added;
  controls (page);
}

static void
running_changed (MeshInstance *instance, gboolean running, GtkWidget *page)
{
  (void) instance;
  (void) running;
  controls (page);
}

static gboolean
matches (gpointer item, gpointer data)
{
  VersionPage *view = data;
  if (!view->query || !*view->query)
    return TRUE;
  MeshComponent *component = item;
  g_autofree gchar *name = g_utf8_casefold (mesh_component_name (component), -1);
  g_autofree gchar *version = g_utf8_casefold (mesh_component_version (component), -1);
  return strstr (name, view->query) || strstr (version, view->query);
}

static void
filter_changed (GtkEditable *entry, VersionPage *view)
{
  g_free (view->query);
  view->query = g_utf8_casefold (gtk_editable_get_text (entry), -1);
  gtk_filter_changed (GTK_FILTER (view->filter), GTK_FILTER_CHANGE_DIFFERENT);
}

static void
refresh (GtkWidget *page, const gchar *uid)
{
  VersionPage *view = view_for (page);
  select_uid (view, uid);
  controls (page);
  if (view->navigate && gtk_widget_get_root (page))
    view->navigate (page, NULL, view->data);
}

static void
work_finished (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) source;
  VersionRequest *request = data;
  g_autoptr (GError) error = NULL;
  if (!mesh_progress_dialog_run_finish (result, &error))
    report (request->page, error);
  view_for (request->page)->running_task = FALSE;
  refresh (request->page, request->uid);
  request_free (request);
}

static void
run_task (GtkWidget *page, MeshTask *task, const gchar *uid)
{
  if (!task || !gtk_widget_get_root (page))
    return;
  VersionPage *view = view_for (page);
  view->running_task = TRUE;
  controls (page);
  VersionRequest *request = g_new0 (VersionRequest, 1);
  request->page = g_object_ref (page);
  request->uid = g_strdup (uid);
  mesh_progress_dialog_run_async (page, task, NULL, NULL, work_finished, request);
}

static void
resolve (GtkWidget *page, const gchar *uid)
{
  g_autoptr (MeshTask) task = mesh_pack_profile_create_update (view_for (page)->profile, MESH_NET_ONLINE, TRUE);
  run_task (page, task, uid);
}

static void
version_picked (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) source;
  VersionRequest *request = data;
  VersionPage *view = view_for (request->page);
  g_autoptr (MeshBaseVersion) version = mesh_version_select_dialog_finish (result, NULL);
  if (version && editable (view))
    {
      g_autoptr (GError) error = NULL;
      if (mesh_pack_profile_set_version (view->profile, request->uid, mesh_base_version_descriptor (version),
                                         g_str_equal (request->uid, "net.minecraft"), &error))
        resolve (request->page, request->uid);
      else
        report (request->page, error);
    }
  request_free (request);
}

static void
pick_version (GtkWidget *page, const gchar *uid, const LoaderChoice *loader)
{
  VersionPage *view = view_for (page);
  g_autoptr (MeshMetaVersionList) versions = view->metadata ? mesh_meta_index_get (view->metadata, uid) : NULL;
  if (!versions)
    return;
  g_autoptr (MeshVersionProxy) proxy = mesh_meta_version_list_proxy (versions);
  g_autoptr (MeshComponent) old = mesh_pack_profile_lookup (view->profile, uid);
  g_autoptr (MeshComponent) game = mesh_pack_profile_lookup (view->profile, "net.minecraft");
  const gchar *mc = game ? mesh_component_version (game) : "";
  const gboolean mappings = g_str_equal (uid, "net.fabricmc.intermediary") || g_str_equal (uid, "org.quiltmc.hashed");
  const gboolean parent_filter = (loader && loader->filter_parent) || mappings;
  if (parent_filter)
    mesh_version_proxy_set_filter (proxy, MESH_VERSION_PARENT, mesh_filter_new_exact (mc));
  g_autofree gchar *title = loader ? g_strdup (g_dpgettext2 (GETTEXT_PACKAGE, "VersionPage|", loader->title)) : mesh_format (C_ ("VersionPage|", "Change %1 version"), (const gchar *[]){ old ? mesh_component_name (old) : uid, NULL });
  g_autofree gchar *empty = loader ? (parent_filter ? g_strconcat (g_dpgettext2 (GETTEXT_PACKAGE, "VersionPage|", loader->empty), mc, NULL) : g_strdup (g_dpgettext2 (GETTEXT_PACKAGE, "VersionPage|", loader->empty))) : NULL;
  const MeshVersionDialogOptions options = {
    .title = title,
    .current = old ? mesh_component_version (old) : NULL,
    .expand_column = -1,
    .empty = mappings ? C_ ("VersionPage|", "No intermediary mappings versions are currently available.") : empty,
    .empty_error = mappings ? C_ ("VersionPage|", "Couldn't load or download the intermediary mappings version lists!") : loader ? g_dpgettext2 (GETTEXT_PACKAGE, "VersionPage|", loader->error)
                                                                                                                                              : NULL,
  };
  VersionRequest *request = g_new0 (VersionRequest, 1);
  request->page = g_object_ref (page);
  request->uid = g_strdup (uid);
  mesh_version_select_dialog_choose (page, MESH_VERSION_LIST (versions), proxy, &options, NULL, version_picked, request);
}

static void
jar_picked (GObject *source, GAsyncResult *result, gpointer data)
{
  VersionRequest *request = data;
  GtkWidget *page = request->page;
  VersionPage *view = view_for (page);
  g_autoptr (GListModel) files = NULL;
  if (request->replace)
    {
      g_autoptr (GFile) file = gtk_file_dialog_open_finish (GTK_FILE_DIALOG (source), result, NULL);
      if (file)
        {
          GListStore *one = g_list_store_new (G_TYPE_FILE);
          g_list_store_append (one, file);
          files = G_LIST_MODEL (one);
        }
    }
  else
    files = gtk_file_dialog_open_multiple_finish (GTK_FILE_DIALOG (source), result, NULL);
  const gchar *local = mesh_minecraft_instance_path (view->instance, MESH_MINECRAFT_LOCAL_LIBRARIES);
  for (guint i = 0; files && editable (view) && i < g_list_model_get_n_items (files); ++i)
    {
      g_autoptr (GFile) file = g_list_model_get_item (files, i);
      g_autofree gchar *path = g_file_get_path (file);
      g_autoptr (GError) error = NULL;
      if (path && !mesh_pack_profile_install_jar (view->profile, path, local, request->replace, &error))
        report (page, error);
    }
  refresh (page, NULL);
  request_free (request);
}

static void
pick_jar (GtkWidget *page, gboolean replace)
{
  g_autoptr (GtkFileDialog) dialog = gtk_file_dialog_new ();
  gtk_file_dialog_set_title (dialog, (replace ? C_ ("VersionPage|", "Select jar") : C_ ("VersionPage|", "Select jar mods")));
  g_autoptr (GtkFileFilter) filter = gtk_file_filter_new ();
  gtk_file_filter_set_name (filter, (replace ? C_ ("VersionPage|", "Minecraft.jar replacement (*.jar)") : C_ ("VersionPage|", "Minecraft.jar mods (*.zip *.jar)")));
  gtk_file_filter_add_suffix (filter, "jar");
  if (!replace)
    gtk_file_filter_add_suffix (filter, "zip");
  g_autoptr (GListStore) filters = g_list_store_new (GTK_TYPE_FILE_FILTER);
  g_list_store_append (filters, filter);
  gtk_file_dialog_set_filters (dialog, G_LIST_MODEL (filters));
  gtk_file_dialog_set_default_filter (dialog, filter);
  g_autofree gchar *path = setting_string (page_settings (page), "CentralModsDir");
  if (*path)
    {
      g_autoptr (GFile) initial = g_file_new_for_path (path);
      gtk_file_dialog_set_initial_folder (dialog, initial);
    }
  VersionRequest *request = g_new0 (VersionRequest, 1);
  request->page = g_object_ref (page);
  request->replace = replace;
  if (replace)
    gtk_file_dialog_open (dialog, parent_window (page), NULL, jar_picked, request);
  else
    gtk_file_dialog_open_multiple (dialog, parent_window (page), NULL, jar_picked, request);
}

static void
empty_picked (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) source;
  g_autoptr (GtkWidget) page = data;
  VersionPage *view = view_for (page);
  g_autoptr (MeshComponentIdentity) identity = mesh_new_component_dialog_finish (result, NULL);
  if (identity && editable (view))
    {
      g_autoptr (GError) error = NULL;
      if (!mesh_pack_profile_install_empty (view->profile, identity->uid, identity->name, &error))
        report (page, error);
      refresh (page, identity->uid);
    }
}

static void
make_empty (GtkWidget *page)
{
  GListModel *items = mesh_pack_profile_model (view_for (page)->profile);
  g_autoptr (GPtrArray) blacklist = g_ptr_array_new_with_free_func (g_free);
  for (guint i = 0; i < g_list_model_get_n_items (items); ++i)
    {
      g_autoptr (MeshComponent) component = g_list_model_get_item (items, i);
      g_ptr_array_add (blacklist, g_strdup (mesh_component_uid (component)));
    }
  g_ptr_array_add (blacklist, NULL);
  mesh_new_component_dialog_choose (page, "", "", (const gchar *const *) blacklist->pdata, NULL, empty_picked, g_object_ref (page));
}

static gboolean
has_account (MeshAccountList *accounts)
{
  GListModel *items = accounts ? mesh_account_list_model (accounts) : NULL;
  for (guint i = 0; items && i < g_list_model_get_n_items (items); ++i)
    {
      g_autoptr (MeshMinecraftAccount) account = g_list_model_get_item (items, i);
      g_autoptr (MeshAuthSession) session = mesh_minecraft_account_session (account, FALSE);
      if (mesh_auth_session_data (session)->player_name && *mesh_auth_session_data (session)->player_name)
        return TRUE;
    }
  return FALSE;
}

static void
download_all (GtkWidget *page)
{
  VersionPage *view = view_for (page);
  if (!has_account (view->accounts))
    {
      mesh_custom_message_box_show (page, C_ ("VersionPage|", "Error"),
                                    C_ ("VersionPage|", "MeshMC cannot download Minecraft or update instances unless you have at least one account added.\nPlease add your Mojang or Minecraft account."));
      return;
    }
  g_autoptr (MeshTask) task = mesh_instance_create_update_task (MESH_INSTANCE (view->instance), TRUE);
  run_task (page, task, NULL);
}

static void
apply_to_component (GtkWidget *page, const gchar *action)
{
  VersionPage *view = view_for (page);
  MeshComponent *selected = gtk_single_selection_get_selected_item (view->selection);
  if (!selected)
    return;
  g_autofree gchar *uid = g_strdup (mesh_component_uid (selected));
  g_autoptr (GError) error = NULL;
  if (g_str_equal (action, "change"))
    {
      const LoaderChoice *loader = NULL;
      for (guint i = 0; i < G_N_ELEMENTS (loaders); ++i)
        if (loaders[i].filter_parent && g_str_equal (uid, loaders[i].uid))
          loader = &loaders[i];
      pick_version (page, uid, loader);
      return;
    }
  if (g_str_equal (action, "remove"))
    mesh_pack_profile_remove (view->profile, uid, &error);
  else if (g_str_equal (action, "customize"))
    mesh_pack_profile_customize (view->profile, uid, &error);
  else if (g_str_equal (action, "revert"))
    mesh_pack_profile_revert (view->profile, uid, &error);
  else if (g_str_equal (action, "edit"))
    {
      g_autofree gchar *path = mesh_pack_profile_patch_path (view->profile, uid);
      if (path && g_file_test (path, G_FILE_TEST_IS_REGULAR))
        {
          g_autofree gchar *editor = setting_string (page_settings (page), "JsonEditor");
          if (*editor)
            mesh_desktop_open_with (editor, path, NULL, NULL, &error);
          else
            mesh_desktop_open_file (path, &error);
        }
    }
  else
    {
      gint from = source_position (view, uid);
      gint to = from + (g_str_equal (action, "up") ? -1 : 1);
      gint count = g_list_model_get_n_items (mesh_pack_profile_model (view->profile));
      if (to == -1)
        to = count - 1;
      if (from >= 0 && to >= 0 && to < count)
        mesh_pack_profile_move (view->profile, from, to, &error);
    }
  report (page, error);
  refresh (page, uid);
}

static void
version_action (GSimpleAction *action, GVariant *parameter, gpointer data)
{
  (void) parameter;
  GtkWidget *page = data;
  VersionPage *view = view_for (page);
  const gchar *name = g_action_get_name (G_ACTION (action));
  if (g_str_equal (name, "open-game") || g_str_equal (name, "open-libraries"))
    {
      const gchar *path = g_str_equal (name, "open-game") ? mesh_instance_path (MESH_INSTANCE (view->instance), MESH_INSTANCE_GAME_ROOT) : mesh_minecraft_instance_path (view->instance, MESH_MINECRAFT_LOCAL_LIBRARIES);
      g_autoptr (GError) error = NULL;
      if (path && !mesh_desktop_open_directory (path, &error))
        report (page, error);
      return;
    }
  if (!editable (view))
    return;
  for (guint i = 0; i < G_N_ELEMENTS (loaders); ++i)
    if (g_str_equal (name, loaders[i].action))
      {
        pick_version (page, loaders[i].uid, &loaders[i]);
        return;
      }
  if (g_str_equal (name, "reload"))
    {
      g_autoptr (GError) error = NULL;
      if (mesh_pack_profile_reload (view->profile, &error))
        resolve (page, NULL);
      else
        report (page, error);
    }
  else if (g_str_equal (name, "mods"))
    {
      if (view->navigate)
        view->navigate (page, "mods", view->data);
    }
  else if (g_str_equal (name, "empty"))
    make_empty (page);
  else if (g_str_equal (name, "all"))
    download_all (page);
  else if (g_str_equal (name, "jar-add") || g_str_equal (name, "jar-replace"))
    pick_jar (page, g_str_equal (name, "jar-replace"));
  else
    apply_to_component (page, name);
}

static void
setup_row (GtkSignalListItemFactory *factory, GtkListItem *item, gpointer data)
{
  (void) factory;
  (void) data;
  GtkWidget *box = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 8);
  GtkWidget *image = gtk_image_new ();
  GtkWidget *name = gtk_label_new (NULL);
  GtkWidget *version = gtk_label_new (NULL);
  gtk_widget_set_hexpand (name, TRUE);
  gtk_label_set_xalign (GTK_LABEL (name), 0);
  gtk_label_set_ellipsize (GTK_LABEL (name), PANGO_ELLIPSIZE_END);
  gtk_widget_add_css_class (version, "dim-label");
  gtk_box_append (GTK_BOX (box), image);
  gtk_box_append (GTK_BOX (box), name);
  gtk_box_append (GTK_BOX (box), version);
  g_object_set_data (G_OBJECT (box), "mesh-component-cell", item);
  gtk_list_item_set_child (item, box);
}

static void
bind_row (GtkSignalListItemFactory *factory, GtkListItem *item, gpointer data)
{
  (void) factory;
  (void) data;
  MeshComponent *component = gtk_list_item_get_item (item);
  GtkWidget *box = gtk_list_item_get_child (item);
  GtkWidget *image = gtk_widget_get_first_child (box);
  GtkLabel *name = GTK_LABEL (gtk_widget_get_next_sibling (image));
  GtkLabel *version = GTK_LABEL (gtk_widget_get_last_child (box));
  MeshVersionFile *patch = mesh_component_patch (component);
  GPtrArray *warnings = patch ? mesh_version_file_warnings (patch) : NULL;
  gtk_label_set_text (name, mesh_component_name (component));
  gtk_label_set_text (version, mesh_component_version (component));
  gtk_image_set_from_icon_name (GTK_IMAGE (image), warnings && warnings->len ? "dialog-warning-symbolic" : mesh_component_enabled (component) ? "object-select-symbolic"
                                                                                                                                              : "action-unavailable-symbolic");
}

static void
menu_closed (GtkPopover *menu, GtkWidget *page)
{
  view_for (page)->menu = NULL;
  mesh_gui_remove_closed_popover (menu);
}

static void
context_menu (GtkGestureClick *gesture, gint presses, gdouble x, gdouble y, GtkWidget *page)
{
  (void) gesture;
  (void) presses;
  VersionPage *view = view_for (page);
  if (view->menu)
    return;
  for (GtkWidget *picked = gtk_widget_pick (view->list, x, y, GTK_PICK_DEFAULT);
       picked && picked != view->list; picked = gtk_widget_get_parent (picked))
    {
      GtkListItem *item = g_object_get_data (G_OBJECT (picked), "mesh-component-cell");
      if (item)
        {
          gtk_single_selection_set_selected (view->selection, gtk_list_item_get_position (item));
          break;
        }
    }
  g_autoptr (GMenuModel) model = mesh_action_bar_create_context_menu (view->toolbar);
  view->menu = GTK_POPOVER (gtk_popover_menu_new_from_model (model));
  gtk_widget_set_parent (GTK_WIDGET (view->menu), view->list);
  const GdkRectangle point = { (gint) x, (gint) y, 1, 1 };
  gtk_popover_set_pointing_to (view->menu, &point);
  g_signal_connect_object (view->menu, "closed", G_CALLBACK (menu_closed), page, 0);
  gtk_popover_popup (view->menu);
}

static void
closed (GtkWidget *page)
{
  VersionPage *view = view_for (page);
  if (view->menu)
    gtk_popover_popdown (view->menu);
}

static GtkWidget *
tool (GtkWidget *page, const gchar *name, const gchar *label, const gchar *icon)
{
  VersionPage *view = view_for (page);
  g_autoptr (GSimpleAction) action = g_simple_action_new (name, NULL);
  g_signal_connect_object (action, "activate", G_CALLBACK (version_action), page, 0);
  g_action_map_add_action (G_ACTION_MAP (view->actions), G_ACTION (action));
  g_autofree gchar *detailed = g_strconcat ("version-page.", name, NULL);
  GtkWidget *button = mesh_action_bar_add_action (view->toolbar, g_dpgettext2 (GETTEXT_PACKAGE, "VersionPage|", label), icon, NULL, detailed, FALSE, NULL);
  gtk_widget_set_hexpand (button, FALSE);
  return button;
}

static void
install_icons (MeshThemeManager *themes, GtkWidget *page)
{
  VersionPage *view = view_for (page);
  g_autoptr (GIcon) mods = mesh_theme_manager_icon (themes, "loadermods");
  mesh_action_bar_set_action_icon (view->install_mods, mods);
  for (guint i = 0; i < G_N_ELEMENTS (loaders); ++i)
    {
      g_autoptr (GIcon) icon = mesh_theme_manager_icon (themes, loaders[i].icon);
      mesh_action_bar_set_action_icon (view->loader_buttons[i], icon ? icon : mods);
    }
}

MeshPageSpec
mesh_version_page_new (MeshMinecraftInstance *instance, MeshSettings *settings, MeshMetaIndex *metadata, MeshAccountList *accounts, MeshThemeManager *themes, void (*navigate) (GtkWidget *, const gchar *, gpointer), gpointer data)
{
  GtkWidget *page = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 8);
  VersionPage *view = g_new0 (VersionPage, 1);
  view->instance = g_object_ref (instance);
  view->profile = g_object_ref (mesh_minecraft_instance_profile (instance));
  view->metadata = metadata ? g_object_ref (metadata) : NULL;
  view->accounts = accounts ? g_object_ref (accounts) : NULL;
  view->navigate = navigate;
  view->data = data;
  page_set_settings (page, settings);
  g_object_set_data_full (G_OBJECT (page), "mesh-version-page", view, free_view);
  view->actions = g_simple_action_group_new ();
  gtk_widget_insert_action_group (page, "version-page", G_ACTION_GROUP (view->actions));

  GtkWidget *list_area = gtk_box_new (GTK_ORIENTATION_VERTICAL, 8);
  view->toolbar = mesh_action_bar_new (GTK_BOX (page), list_area, "versionToolBar");
  mesh_action_bar_promote (view->toolbar, tool (page, "change", NC_ ("VersionPage|", "Change version"), NULL));
  tool (page, "up", NC_ ("VersionPage|", "Move up"), "go-up-symbolic");
  tool (page, "down", NC_ ("VersionPage|", "Move down"), "go-down-symbolic");
  tool (page, "remove", NC_ ("VersionPage|", "Remove"), "list-remove-symbolic");
  mesh_action_bar_add_separator (view->toolbar);
  tool (page, "customize", NC_ ("VersionPage|", "Customize"), NULL);
  tool (page, "edit", NC_ ("VersionPage|", "Edit"), NULL);
  tool (page, "revert", NC_ ("VersionPage|", "Revert"), NULL);
  mesh_action_bar_add_separator (view->toolbar);
  for (guint i = 0; i < G_N_ELEMENTS (loaders); ++i)
    view->loader_buttons[i] = tool (page, loaders[i].action, loaders[i].button, NULL);
  view->install_mods = tool (page, "mods", NC_ ("VersionPage|", "Install mods"), NULL);
  mesh_action_bar_promote (view->toolbar, view->install_mods);
  if (themes)
    {
      install_icons (themes, page);
      g_signal_connect_object (themes, "applied", G_CALLBACK (install_icons), page, 0);
    }
  mesh_action_bar_add_separator (view->toolbar);
  tool (page, "jar-add", NC_ ("VersionPage|", "Add to Minecraft.jar"), NULL);
  tool (page, "jar-replace", NC_ ("VersionPage|", "Replace Minecraft.jar"), NULL);
  tool (page, "empty", NC_ ("VersionPage|", "Add Empty"), NULL);
  mesh_action_bar_add_separator (view->toolbar);
  tool (page, "open-game", NC_ ("VersionPage|", "Open .minecraft"), "folder-open-symbolic");
  tool (page, "open-libraries", NC_ ("VersionPage|", "Open libraries"), NULL);
  mesh_action_bar_add_separator (view->toolbar);
  tool (page, "reload", NC_ ("VersionPage|", "Reload"), "view-refresh-symbolic");
  tool (page, "all", NC_ ("VersionPage|", "Download All"), "folder-download-symbolic");

  GtkWidget *filter_entry = gtk_search_entry_new ();
  gtk_search_entry_set_placeholder_text (GTK_SEARCH_ENTRY (filter_entry), C_ ("VersionPage|", "Filter:"));
  view->filter = gtk_custom_filter_new (matches, view, NULL);
  GtkFilterListModel *filtered = gtk_filter_list_model_new (g_object_ref (mesh_pack_profile_model (view->profile)),
                                                            GTK_FILTER (g_object_ref (view->filter)));
  view->selection = gtk_single_selection_new (G_LIST_MODEL (filtered));
  GtkListItemFactory *factory = gtk_signal_list_item_factory_new ();
  g_signal_connect (factory, "setup", G_CALLBACK (setup_row), NULL);
  g_signal_connect (factory, "bind", G_CALLBACK (bind_row), NULL);
  view->list = gtk_list_view_new (GTK_SELECTION_MODEL (g_object_ref (view->selection)), factory);
  GtkWidget *scroll = gtk_scrolled_window_new ();
  gtk_widget_set_vexpand (scroll, TRUE);
  gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (scroll), view->list);
  gtk_box_append (GTK_BOX (list_area), scroll);
  gtk_box_append (GTK_BOX (list_area), filter_entry);
  view->problems = mesh_error_frame_new ();
  gtk_box_append (GTK_BOX (list_area), view->problems);

  g_signal_connect (filter_entry, "search-changed", G_CALLBACK (filter_changed), view);
  g_signal_connect_object (view->selection, "notify::selected-item", G_CALLBACK (selection_changed), page, 0);
  g_signal_connect_object (mesh_pack_profile_model (view->profile), "items-changed", G_CALLBACK (components_changed), page, 0);
  g_signal_connect_object (instance, "running-status-changed", G_CALLBACK (running_changed), page, 0);
  GtkGesture *click = gtk_gesture_click_new ();
  gtk_gesture_single_set_button (GTK_GESTURE_SINGLE (click), GDK_BUTTON_SECONDARY);
  g_signal_connect_object (click, "pressed", G_CALLBACK (context_menu), page, 0);
  gtk_widget_add_controller (view->list, GTK_EVENT_CONTROLLER (click));
  controls (page);
  return (MeshPageSpec){ .id = "version", .title = C_ ("VersionPage|", "Version"), .help = "Instance-Version", .content = page, .closed = closed };
}
