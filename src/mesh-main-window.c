#include "BuildConfig.h"
#include "mesh-desktop-integration.h"
#include "mesh-desktop-services.h"
#include "mesh-instance-copy-task.h"
#include "mesh-instance-shortcuts.h"
#include "mesh-jprofiler.h"
#include "mesh-jvisualvm.h"
#include "mesh-news-entry.h"
#include "mesh-pages.h"
#include "mesh-settings-page.h"
#include "mesh-time.h"
#include "mesh-windows.h"

typedef struct
{
  MeshApplication *app;
  const MeshServices *services;
  GtkWindow *window;
  GtkWidget *view, *add_button, *launch, *compact_launch, *edit, *zoom, *empty;
  GtkMenuButton *menu_button, *instance_menu, *view_menu;
  GtkSearchBar *search;
  GtkToggleButton *search_button;
  AdwWindowTitle *title;
  GtkLabel *status, *playtime;
  GMenu *news_items;
  GMenu *account_items, *launch_items, *export_items, *instance_items, *help, *primary_menu;
  MeshInstance *instance;
  gulong instance_changed, running_changed;
  GCancellable *cancel;
  guint notification_index, playtime_timer;
  gboolean notifying, closed, zoom_sync;
} MainWindow;

typedef struct
{
  GtkWindow *window;
  MeshInstance *instance;
  gchar *group;
} PendingAction;

typedef struct
{
  const gchar *name, *label;
} MenuEntry;

static const MenuEntry instance_entries[] = {
  { "icon", mesh_tr_context_noop ("MainWindow|", "Change Icon") },
  { "rename", mesh_tr_context_noop ("MainWindow|", "Rename") },
  { "group", mesh_tr_context_noop ("MainWindow|", "Change Group") },
  { "launch", mesh_tr_context_noop ("MainWindow|", "Launch") },
  { "offline", mesh_tr_context_noop ("MainWindow|", "Launch Offline") },
  { "edit", mesh_tr_context_noop ("MainWindow|", "Edit Instance") },
  { "notes", mesh_tr_context_noop ("MainWindow|", "Edit Notes") },
  { "mods", mesh_tr_context_noop ("MainWindow|", "View Mods") },
  { "worlds", mesh_tr_context_noop ("MainWindow|", "View Worlds") },
  { "screenshots", mesh_tr_context_noop ("MainWindow|", "Manage Screenshots") },
  { "game-folder", mesh_tr_context_noop ("MainWindow|", "Minecraft Folder") },
  { "config-folder", mesh_tr_context_noop ("MainWindow|", "Config Folder") },
  { "instance-folder", mesh_tr_context_noop ("MainWindow|", "Instance Folder") },
  { "shortcut", mesh_tr_context_noop ("MainWindow|", "Create Shortcut") },
  { "export", mesh_tr_context_noop ("MainWindow|", "Export Instance") },
  { "delete", mesh_tr_context_noop ("MainWindow|", "Delete") },
  { "copy", mesh_tr_context_noop ("MainWindow|", "Copy Instance") },
};

static const MenuEntry mac_folders[] = {
  { "root-folder", mesh_tr_context_noop ("MainWindow|", "Launcher Root") },
  { "instances-folder", mesh_tr_context_noop ("MainWindow|", "Instances") },
  { "central-mods", mesh_tr_context_noop ("MainWindow|", "Central Mods") },
  { "skins-folder", mesh_tr_context_noop ("MainWindow|", "Skins") },
  { "java-folder", mesh_tr_context_noop ("MainWindow|", "Java") },
  { "icons-folder", mesh_tr_context_noop ("MainWindow|", "Instance Icons") },
  { "logs", mesh_tr_context_noop ("MainWindow|", "Logs") },
};

static MainWindow *
view_for (GtkWindow *window)
{
  return g_object_get_data (G_OBJECT (window), "mesh-main-window");
}

static void
clear_instance (MainWindow *view)
{
  if (view->instance_changed)
    g_clear_signal_handler (&view->instance_changed, view->instance);
  if (view->running_changed)
    g_clear_signal_handler (&view->running_changed, view->instance);
  g_clear_object (&view->instance);
}

static void
view_free (gpointer data)
{
  MainWindow *view = data;
  g_clear_handle_id (&view->playtime_timer, g_source_remove);
  g_cancellable_cancel (view->cancel);
  g_object_unref (view->cancel);
  clear_instance (view);
  g_object_unref (view->account_items);
  g_object_unref (view->launch_items);
  g_object_unref (view->export_items);
  g_object_unref (view->news_items);
  g_object_unref (view->instance_items);
  g_object_unref (view->help);
  g_object_unref (view->primary_menu);
  g_free (view);
}

static PendingAction *
pending_new (MainWindow *view)
{
  PendingAction *action = g_new0 (PendingAction, 1);
  action->window = g_object_ref (view->window);
  action->instance = view->instance ? g_object_ref (view->instance) : NULL;
  return action;
}

static void
pending_free (PendingAction *action)
{
  g_object_unref (action->window);
  g_clear_object (&action->instance);
  g_free (action->group);
  g_free (action);
}

G_DEFINE_AUTOPTR_CLEANUP_FUNC (PendingAction, pending_free)

static void
show_error (MainWindow *view, const gchar *title, const GError *error)
{
  if (!view->closed && error && !g_error_matches (error, G_IO_ERROR, G_IO_ERROR_CANCELLED))
    mesh_custom_message_box_show (GTK_WIDGET (view->window), title, error->message);
}

static void
instance_loaded (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) source;
  g_autoptr (GtkWindow) window = data;
  g_autoptr (GError) error = NULL;
  mesh_progress_dialog_run_finish (result, &error);
  show_error (view_for (window), mesh_tr_context ("MainWindow|", "Instance load failed"), error);
}

static void
instance_created (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) source;
  g_autoptr (GtkWindow) window = data;
  MainWindow *view = view_for (window);
  g_autoptr (GError) error = NULL;
  g_autofree gchar *id = mesh_gui_run_instance_task_finish (result, &error);
  if (view->closed)
    return;
  if (!id)
    {
      show_error (view, mesh_tr_context ("MainWindow|", "Error"), error);
      return;
    }
  mesh_main_window_select (window, id);
  g_autoptr (MeshInstance) instance = mesh_instance_list_find (view->services->instances, id);
  GListModel *accounts = mesh_account_list_model (view->services->accounts);
  gboolean valid = FALSE;
  for (guint i = 0; i < g_list_model_get_n_items (accounts); ++i)
    {
      g_autoptr (MeshMinecraftAccount) account = g_list_model_get_item (accounts, i);
      g_autoptr (JsonObject) record = mesh_minecraft_account_write (account);
      if (mesh_account_data_can_play (record))
        {
          valid = TRUE;
          break;
        }
    }
  if (valid && instance)
    {
      g_autoptr (MeshTask) task = mesh_instance_create_update_task (instance, TRUE);
      if (task)
        mesh_progress_dialog_run_async (GTK_WIDGET (window), task, mesh_tr_context ("MainWindow|", "Stop"), view->cancel, instance_loaded, g_object_ref (window));
    }
  else
    mesh_custom_message_box_show (GTK_WIDGET (window), mesh_tr_context ("MainWindow|", "Error"),
                                  mesh_tr_context ("MainWindow|", "The launcher cannot download Minecraft or update instances unless you have at least one account added.\nPlease add your Mojang or Minecraft account."));
}

static void
run_instance_task (MainWindow *view, MeshInstanceTask *task)
{
  mesh_gui_run_instance_task_async (GTK_WIDGET (view->window), view->services->instances, task,
                                    mesh_tr_context ("MainWindow|", "Creating instance…"), mesh_tr_context ("MainWindow|", "Stop"), instance_created, g_object_ref (view->window));
}

static void
new_selected (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) source;
  g_autoptr (GtkWindow) window = data;
  MainWindow *view = view_for (window);
  g_autoptr (GError) error = NULL;
  g_autoptr (MeshInstanceTask) task = mesh_new_instance_dialog_finish (result, &error);
  if (task && !view->closed)
    {
      const gchar *group = mesh_instance_task_options (task)->group;
      write_setting (view->services->settings, "LastUsedGroupForNewInstance", g_variant_new_string (group ? group : ""), NULL);
      run_instance_task (view, task);
    }
  else
    show_error (view, mesh_tr_context ("MainWindow|", "Error"), error);
}

static void
add_instance (MainWindow *view, const gchar *uri, const gchar *group)
{
  const MeshServices *s = view->services;
  g_autofree gchar *previous = group ? NULL : setting_string (s->settings, "LastUsedGroupForNewInstance");
  GtkWindow *dialog = mesh_new_instance_dialog_new (view->window, s->instances, s->icons, s->settings, group ? group : previous);
  MeshPageSpec pages[] = {
    mesh_vanilla_page_new (dialog, s->metadata),
    mesh_atl_page_new (dialog, s->metadata, s->session, s->cache),
    mesh_flame_page_new (dialog, s->session, s->cache),
    mesh_ftba_page_new (dialog),
    mesh_ftb_legacy_page_new (dialog, s->data_directory, s->session, s->cache),
    mesh_modrinth_page_new (dialog, s->session, s->cache),
    mesh_technic_page_new (dialog, s->session, s->cache),
    mesh_import_page_new (dialog),
  };
  const MeshPageSpec *import = &pages[G_N_ELEMENTS (pages) - 1];
  const gchar *icons[] = { "minecraft", "atlauncher", "flame", "ftb_logo", "ftb_logo", "modrinth", "technic", "viewfolder" };
  G_STATIC_ASSERT (G_N_ELEMENTS (icons) == G_N_ELEMENTS (pages));
  for (guint i = 0; i < G_N_ELEMENTS (pages); ++i)
    {
      pages[i].icon_name = icons[i];
      mesh_new_instance_dialog_add_page (dialog, &pages[i]);
    }
  if (uri)
    mesh_import_page_set_url (import->content, uri);
  mesh_new_instance_dialog_choose (dialog, uri ? import->id : pages[0].id, new_selected, g_object_ref (view->window));
}

void
mesh_main_window_add_instance (GtkWindow *window, const gchar *uri)
{
  add_instance (view_for (window), uri, NULL);
}

static void
copy_selected (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) source;
  g_autoptr (PendingAction) action = data;
  MainWindow *view = view_for (action->window);
  g_autoptr (GError) error = NULL;
  g_autoptr (MeshInstanceIdentity) identity = mesh_copy_instance_dialog_finish (result, &error);
  if (identity && !view->closed && mesh_instance_status (action->instance) == MESH_INSTANCE_PRESENT)
    {
      g_autoptr (MeshInstanceTask) task = mesh_instance_copy_task_new (mesh_instance_root (action->instance),
                                                                       identity->copy_saves, identity->keep_playtime);
      const MeshInstanceTaskOptions options = { .name = identity->name, .group = identity->group, .icon = identity->icon_key };
      mesh_instance_task_configure (task, &options);
      run_instance_task (view, task);
    }
  else
    show_error (view, mesh_tr_context ("MainWindow|", "Error"), error);
}

static void
icon_selected (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) source;
  g_autoptr (PendingAction) action = data;
  MainWindow *view = view_for (action->window);
  g_autoptr (GError) error = NULL;
  g_autofree gchar *key = mesh_icon_picker_dialog_finish (result, &error);
  if (key && !view->closed && mesh_instance_status (action->instance) == MESH_INSTANCE_PRESENT)
    {
      g_autoptr (GVariant) value = g_variant_ref_sink (g_variant_new_string (key));
      if (mesh_instance_set_setting (action->instance, "iconKey", value, &error))
        mesh_main_window_refresh (view->window);
    }
  show_error (view, mesh_tr_context ("MainWindow|", "Error"), error);
}

static void
confirm (MainWindow *view, const gchar *title, const gchar *message, GAsyncReadyCallback callback, PendingAction *action)
{
  AdwAlertDialog *dialog = mesh_custom_message_box_new (title, message, FALSE);
  adw_alert_dialog_add_responses (dialog, "cancel", mesh_tr ("Cancel"), "delete", mesh_tr_context ("MainWindow|", "Delete"), NULL);
  adw_alert_dialog_set_response_appearance (dialog, "delete", ADW_RESPONSE_DESTRUCTIVE);
  adw_alert_dialog_set_default_response (dialog, "cancel");
  adw_alert_dialog_set_close_response (dialog, "cancel");
  adw_alert_dialog_choose (dialog, GTK_WIDGET (view->window), view->cancel, callback, action);
}

static void
delete_selected (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (PendingAction) action = data;
  MainWindow *view = view_for (action->window);
  const gchar *response = adw_alert_dialog_choose_finish (ADW_ALERT_DIALOG (source), result);
  if (view->closed || g_strcmp0 (response, "delete") != 0)
    return;
  g_autoptr (GError) error = NULL;
  if (action->group)
    mesh_instance_list_remove_group (view->services->instances, action->group, &error);
  else if (action->instance)
    {
      const gchar *id = mesh_instance_id (action->instance);
      g_autoptr (MeshInstance) current = mesh_instance_list_find (view->services->instances, id);
      if (current == action->instance &&
          !mesh_instance_is_running (action->instance))
        mesh_instance_list_delete (view->services->instances, id, &error);
    }
  show_error (view, mesh_tr_context ("MainWindow|", "Error"), error);
}

static void
delete_instance (MainWindow *view)
{
  g_autofree gchar *name = mesh_instance_name (view->instance);
  g_autofree gchar *message = mesh_tr_format ("MainWindow|",
                                              "About to delete: %1\nThis is permanent and will completely delete the instance.", (const gchar *[]){ name, NULL });
  guint shortcuts = mesh_instance_shortcuts_count (mesh_instance_root (view->instance));
  g_autofree gchar *extra = shortcuts ? g_strdup_printf ("\n%u %s", shortcuts, mesh_tr_context ("MainWindow|", "associated shortcut(s) will also be deleted.")) : NULL;
  g_autofree gchar *body = g_strconcat (message, extra ? extra : "", "\n\n", mesh_tr_context ("MainWindow|", "Are you sure?"), NULL);
  confirm (view, mesh_tr_context ("MainWindow|", "CAREFUL!"), body, delete_selected, pending_new (view));
}

static void
group_list_selected (AdwComboRow *row, GParamSpec *property, GtkEditable *entry)
{
  (void) property;
  GtkStringObject *selected = adw_combo_row_get_selected_item (row);
  if (selected)
    gtk_editable_set_text (entry, gtk_string_object_get_string (selected));
}

static void
group_chosen (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (PendingAction) action = data;
  MainWindow *view = view_for (action->window);
  const gchar *response = adw_alert_dialog_choose_finish (ADW_ALERT_DIALOG (source), result);
  if (view->closed || g_strcmp0 (response, "ok") != 0 || mesh_instance_status (action->instance) != MESH_INSTANCE_PRESENT)
    return;
  GtkEditable *entry = g_object_get_data (source, "mesh-group");
  g_autofree gchar *group = g_strstrip (g_strdup (gtk_editable_get_text (entry)));
  g_autoptr (GError) error = NULL;
  mesh_instance_list_set_group (view->services->instances, mesh_instance_id (action->instance), group, &error);
  show_error (view, mesh_tr_context ("MainWindow|", "Error"), error);
}

static void
change_group (MainWindow *view)
{
  const gchar *current = mesh_instance_list_group (view->services->instances, mesh_instance_id (view->instance));
  AdwAlertDialog *dialog = ADW_ALERT_DIALOG (adw_alert_dialog_new (mesh_tr_context ("MainWindow|", "Group name"), mesh_tr_context ("MainWindow|", "Enter a new group name.")));
  GtkWidget *group = adw_preferences_group_new ();
  GtkWidget *entry = page_entry (ADW_PREFERENCES_GROUP (group), mesh_tr_context ("MainWindow|", "Group name"), current ? current : "", FALSE);
  g_auto (GStrv) groups = mesh_instance_list_groups (view->services->instances);
  g_autoptr (GtkStringList) choices = gtk_string_list_new (NULL);
  gtk_string_list_append (choices, "");
  guint selected = 0;
  for (guint i = 0; groups && groups[i]; ++i)
    if (*groups[i])
      {
        if (g_strcmp0 (current, groups[i]) == 0)
          selected = g_list_model_get_n_items (G_LIST_MODEL (choices));
        gtk_string_list_append (choices, groups[i]);
      }
  AdwComboRow *existing = ADW_COMBO_ROW (adw_combo_row_new ());
  adw_preferences_row_set_title (ADW_PREFERENCES_ROW (existing), mesh_tr_context ("MainWindow|", "Group"));
  adw_combo_row_set_model (existing, G_LIST_MODEL (choices));
  adw_combo_row_set_selected (existing, selected);
  adw_preferences_group_add (ADW_PREFERENCES_GROUP (group), GTK_WIDGET (existing));
  g_signal_connect_object (existing, "notify::selected", G_CALLBACK (group_list_selected), entry, 0);
  adw_alert_dialog_set_extra_child (dialog, group);
  g_object_set_data (G_OBJECT (dialog), "mesh-group", entry);
  adw_alert_dialog_add_responses (dialog, "cancel", mesh_tr ("Cancel"), "ok", mesh_tr ("OK"), NULL);
  adw_alert_dialog_set_default_response (dialog, "ok");
  adw_alert_dialog_set_response_appearance (dialog, "ok", ADW_RESPONSE_SUGGESTED);
  adw_alert_dialog_set_close_response (dialog, "cancel");
  adw_alert_dialog_choose (dialog, GTK_WIDGET (view->window), view->cancel, group_chosen, pending_new (view));
}

static void
open_folder (MainWindow *view, const gchar *path)
{
  g_autoptr (GError) error = NULL;
  if (path && *path && (!mesh_fs_ensure_directory (path, &error) || !mesh_desktop_open_directory (path, &error)))
    show_error (view, mesh_tr_context ("MainWindow|", "Error"), error);
}

static void
open_uri (MainWindow *view, const gchar *uri)
{
  g_autoptr (GError) error = NULL;
  if (uri && *uri && !mesh_desktop_open_uri (uri, &error))
    show_error (view, mesh_tr_context ("MainWindow|", "Error"), error);
}

static void
open_news (MainWindow *view, gboolean articles)
{
  if (!view->services->news)
    return;
  GtkWindow *dialog = mesh_news_viewer_dialog_new (view->window, view->services->news, articles);
  gtk_window_present (dialog);
}

static const struct
{
  const gchar *action, *setting, *path;
} folders[] = {
  { "root-folder", NULL, "." },
  { "instances-folder", "InstanceDir", NULL },
  { "central-mods", "CentralModsDir", NULL },
  { "skins-folder", "SkinsDir", NULL },
  { "java-folder", "JavaDir", NULL },
  { "icons-folder", "IconsDir", NULL },
};

static void
show_shortcuts (MainWindow *view)
{
  const MenuEntry entries[] = {
    { "win.add", mesh_tr_context_noop ("MainWindow|", "Add Instance") },
    { "win.rename", mesh_tr_context_noop ("MainWindow|", "Rename Instance") },
    { "win.reload", mesh_tr_context_noop ("MainWindow|", "Reload Instances") },
    { "win.instance-menu", mesh_tr_context_noop ("MainWindow|", "Instance Actions") },
    { "win.search", mesh_tr_context_noop ("MainWindow|", "Search Instances") },
    { "win.show-menu", mesh_tr_context_noop ("MainWindow|", "Main Menu") },
    { "app.preferences", mesh_tr_context_noop ("MainWindow|", "Preferences") },
    { "win.help", mesh_tr_context_noop ("MainWindow|", "Help") },
    { "win.close", mesh_tr_context_noop ("MainWindow|", "Close Window") },
    { "app.quit", mesh_tr_context_noop ("MainWindow|", "Quit") },
  };
  AdwDialog *dialog = adw_dialog_new ();
  adw_dialog_set_title (dialog, mesh_tr_context ("MainWindow|", "Keyboard Shortcuts"));
  adw_dialog_set_content_width (dialog, 420);
  GtkWidget *layout = adw_toolbar_view_new ();
  adw_toolbar_view_add_top_bar (ADW_TOOLBAR_VIEW (layout), adw_header_bar_new ());
  GtkWidget *page = adw_preferences_page_new ();
  AdwPreferencesGroup *group = ADW_PREFERENCES_GROUP (adw_preferences_group_new ());
  adw_preferences_page_add (ADW_PREFERENCES_PAGE (page), group);
  for (guint i = 0; i < G_N_ELEMENTS (entries); ++i)
    {
      g_auto (GStrv) accelerators = gtk_application_get_accels_for_action (view->services->gtk, entries[i].name);
      if (!accelerators[0])
        continue;
      AdwActionRow *row = ADW_ACTION_ROW (adw_action_row_new ());
      adw_preferences_row_set_title (ADW_PREFERENCES_ROW (row), mesh_tr_context ("MainWindow|", entries[i].label));
      adw_action_row_add_suffix (row, gtk_shortcut_label_new (accelerators[0]));
      adw_preferences_group_add (group, GTK_WIDGET (row));
    }
  adw_toolbar_view_set_content (ADW_TOOLBAR_VIEW (layout), page);
  adw_dialog_set_child (dialog, layout);
  adw_dialog_present (dialog, GTK_WIDGET (view->window));
}

static void
activate (GSimpleAction *action, GVariant *parameter, gpointer data)
{
  MainWindow *view = data;
  const MeshServices *s = view->services;
  const gchar *name = g_action_get_name (G_ACTION (action));
  const gchar *argument = parameter ? g_variant_get_string (parameter, NULL) : NULL;
  MeshInstance *instance = view->instance;
#define ACTION(value) g_str_equal (name, value)
  if (ACTION ("add") || ACTION ("add-group"))
    add_instance (view, NULL, argument);
  else if (ACTION ("delete-group"))
    {
      g_autofree gchar *message = mesh_tr_format ("MainWindow|", "Are you sure you want to delete the group %1",
                                                  (const gchar *[]){ argument, NULL });
      PendingAction *pending = pending_new (view);
      pending->group = g_strdup (argument);
      confirm (view, mesh_tr_context ("MainWindow|", "Delete group"), message, delete_selected, pending);
    }
  else if (ACTION ("settings"))
    mesh_application_show_settings (view->app, view->window, NULL);
  else if (ACTION ("show-menu"))
    gtk_menu_button_popup (view->menu_button);
  else if (ACTION ("instance-menu"))
    gtk_menu_button_popup (view->instance_menu);
  else if (ACTION ("search"))
    gtk_search_bar_set_search_mode (view->search, !gtk_search_bar_get_search_mode (view->search));
  else if (ACTION ("shortcuts"))
    show_shortcuts (view);
  else if (ACTION ("close"))
    {
      AdwDialog *dialog = adw_application_window_get_visible_dialog (ADW_APPLICATION_WINDOW (view->window));
      if (dialog)
        adw_dialog_close (dialog);
      else
        gtk_window_close (view->window);
    }
  else if (ACTION ("help"))
    open_uri (view, "https://projecttick.org/wiki");
  else if (ACTION ("accounts"))
    mesh_application_show_accounts (view->app, view->window);
  else if (ACTION ("account"))
    {
      g_autoptr (GError) error = NULL;
      g_autoptr (MeshMinecraftAccount) account = argument && *argument ? mesh_account_list_find_id (s->accounts, argument) : NULL;
      if (!argument || !*argument || account)
        mesh_account_list_set_default (s->accounts, account, &error);
      show_error (view, mesh_tr_context ("MainWindow|", "Error"), error);
    }
  else if (ACTION ("news") || ACTION ("more-news"))
    open_news (view, ACTION ("news"));
  else if (ACTION ("about"))
    mesh_about_dialog_show (GTK_WIDGET (view->window));
  else if (ACTION ("bug"))
    open_uri (view, mesh_build_config.bug_tracker_url);
  else if (ACTION ("discord"))
    open_uri (view, mesh_build_config.discord_url);
  else if (ACTION ("reddit"))
    open_uri (view, mesh_build_config.subreddit_url);
  else if (ACTION ("support"))
    open_uri (view, mesh_build_config.patreon_url);
  else if (ACTION ("reload"))
    {
      g_autoptr (GError) error = NULL;
      mesh_instance_list_reload (s->instances, &error);
      show_error (view, mesh_tr_context ("MainWindow|", "Error"), error);
    }
  else if (ACTION ("logs"))
    {
      g_autofree gchar *filename = g_strconcat (mesh_build_config.launcher_name, "-0.log", NULL);
      g_autofree gchar *path = g_build_filename (s->data_directory, filename, NULL);
      g_autoptr (GError) error = NULL;
      mesh_desktop_open_file (path, &error);
      show_error (view, mesh_tr_context ("MainWindow|", "Error"), error);
    }
  else
    {
      for (guint i = 0; i < G_N_ELEMENTS (folders); ++i)
        if (ACTION (folders[i].action))
          {
            g_autofree gchar *path = folders[i].setting ? setting_string (s->settings, folders[i].setting) : g_build_filename (s->data_directory, folders[i].path, NULL);
            open_folder (view, path);
            return;
          }
      if (!instance)
        return;
      if (ACTION ("launch") && mesh_instance_is_running (instance))
        mesh_application_kill (view->app, instance);
      else if (ACTION ("launch") || ACTION ("offline") || ACTION ("demo") || ACTION ("launch-as"))
        mesh_application_launch (view->app, instance, view->window, !ACTION ("offline") && !ACTION ("demo"),
                                 ACTION ("demo"), argument, NULL, NULL);
      else if (ACTION ("jprofiler-online") || ACTION ("jprofiler-offline") ||
               ACTION ("jvisualvm-online") || ACTION ("jvisualvm-offline"))
        {
          g_autoptr (MeshProfiler) profiler = g_str_has_prefix (name, "jprofiler-") ? mesh_jprofiler_new (s->settings) : mesh_jvisualvm_new (s->settings);
          mesh_application_launch_profiled (view->app, instance, view->window, g_str_has_suffix (name, "-online"), profiler);
        }
      else if (ACTION ("edit") || ACTION ("notes") || ACTION ("mods") || ACTION ("worlds") || ACTION ("screenshots") || ACTION ("instance-settings"))
        mesh_application_show_instance (view->app, instance,
                                        ACTION ("edit") ? "version" : ACTION ("instance-settings") ? "settings"
                                                                                                   : name);
      else if (ACTION ("rename"))
        mesh_instance_view_rename_selected (view->view);
      else if (ACTION ("group"))
        change_group (view);
      else if (ACTION ("icon"))
        {
          g_autofree gchar *icon = mesh_instance_icon (instance);
          mesh_icon_picker_dialog_choose (GTK_WIDGET (view->window), s->icons, s->settings, icon, view->cancel,
                                          icon_selected, pending_new (view));
        }
      else if (ACTION ("game-folder") || ACTION ("instance-mods-folder") || ACTION ("config-folder") || ACTION ("instance-folder"))
        open_folder (view, ACTION ("instance-folder") ? mesh_instance_root (instance) : mesh_instance_path (instance, ACTION ("game-folder") ? MESH_INSTANCE_GAME_ROOT : ACTION ("instance-mods-folder") ? MESH_INSTANCE_MODS_ROOT
                                                                                                                                                                                                         : MESH_INSTANCE_CONFIG_ROOT));
      else if (ACTION ("shortcut"))
        gtk_window_present (mesh_create_shortcut_dialog_new (view->window, instance, s->accounts, s->icons, s->settings,
                                                             s->program, s->data_directory));
      else if (ACTION ("export"))
        gtk_window_present (mesh_export_instance_dialog_new (view->window, instance, s->icons));
      else if ((ACTION ("export-modrinth") || ACTION ("export-curseforge")) && MESH_IS_MINECRAFT_INSTANCE (instance))
        gtk_window_present (mesh_export_pack_dialog_new (view->window, MESH_MINECRAFT_INSTANCE (instance), ACTION ("export-modrinth")));
      else if (ACTION ("copy"))
        mesh_copy_instance_dialog_choose (GTK_WIDGET (view->window), s->instances, instance, s->icons, s->settings, view->cancel,
                                          copy_selected, pending_new (view));
      else if (ACTION ("delete"))
        delete_instance (view);
    }
#undef ACTION
}

static void
enable_action (MainWindow *view, const gchar *name, gboolean enabled)
{
  GAction *action = g_action_map_lookup_action (G_ACTION_MAP (view->window), name);
  g_simple_action_set_enabled (G_SIMPLE_ACTION (action), enabled);
}

static void
append_target (GMenu *menu, const gchar *title, const gchar *action, const gchar *target, GIcon *icon)
{
  g_autofree gchar *name = g_strconcat ("win.", action, NULL);
  g_autoptr (GMenuItem) item = g_menu_item_new (title, NULL);
  g_menu_item_set_action_and_target (item, name, "s", target);
  if (icon)
    g_menu_item_set_icon (item, icon);
  g_menu_append_item (menu, item);
}

static void
append_action (GMenu *menu, const gchar *title, const gchar *action)
{
  g_autofree gchar *name = g_strconcat ("win.", action, NULL);
  g_menu_append (menu, title, name);
}

static void
append_themed (MainWindow *view, GMenu *menu, const gchar *label, const gchar *action, const gchar *icon_name)
{
  g_autofree gchar *name = g_strconcat ("win.", action, NULL);
  g_autoptr (GMenuItem) item = g_menu_item_new (label, name);
  g_autoptr (GIcon) icon = mesh_theme_manager_icon (view->services->themes, icon_name);
  g_menu_item_set_icon (item, icon);
  g_menu_append_item (menu, item);
}

static void
append_items (GMenu *menu, const MenuEntry *entries, gsize count)
{
  for (guint i = 0; i < count; ++i)
    append_action (menu, mesh_tr_context ("MainWindow|", entries[i].label), entries[i].name);
}

static void
refresh_accounts (MainWindow *view)
{
  MeshAccountList *accounts = view->services->accounts;
  GListModel *model = mesh_account_list_model (accounts);
  MeshMinecraftAccount *current = mesh_account_list_default (accounts);
  GAction *choice = g_action_map_lookup_action (G_ACTION_MAP (view->window), "account");
  g_simple_action_set_state (G_SIMPLE_ACTION (choice), g_variant_new_string (current ? mesh_minecraft_account_id (current) : ""));
  g_menu_remove_all (view->account_items);
  g_autoptr (GMenu) profiles = g_menu_new ();
  g_autoptr (GMenu) launch_accounts = g_menu_new ();
  for (guint i = 0; i < g_list_model_get_n_items (model); ++i)
    {
      g_autoptr (MeshMinecraftAccount) account = g_list_model_get_item (model, i);
      const gchar *name = mesh_minecraft_account_profile_name (account);
      const gchar *tag = mesh_minecraft_account_gamertag (account);
      const gchar *label = name && *name ? name : tag && *tag ? tag
                                                              : mesh_tr_context ("MainWindow|", "Unknown account");
      const gchar *id = mesh_minecraft_account_id (account);
      g_autoptr (GdkPixbuf) face = mesh_minecraft_account_face (account);
      g_autofree gchar *png = NULL;
      gsize length = 0;
      g_autoptr (GIcon) icon = NULL;
      if (face && gdk_pixbuf_save_to_buffer (face, &png, &length, "png", NULL, NULL))
        {
          g_autoptr (GBytes) bytes = g_bytes_new_take (g_steal_pointer (&png), length);
          icon = g_bytes_icon_new (bytes);
        }
      if (!icon)
        icon = mesh_theme_manager_icon (view->services->themes, "noaccount");
      append_target (profiles, label, "account", id, icon);
      append_target (launch_accounts, label, "launch-as", id, icon);
    }
  if (g_menu_model_get_n_items (G_MENU_MODEL (profiles)))
    {
      g_autoptr (GIcon) icon = mesh_theme_manager_icon (view->services->themes, "noaccount");
      append_target (profiles, mesh_tr_context ("MainWindow|", "No Default Account"), "account", "", icon);
      g_menu_append_section (view->account_items, NULL, G_MENU_MODEL (profiles));
    }
  append_themed (view, view->account_items, mesh_tr_context ("MainWindow|", "Manage Accounts"), "accounts", "accounts");

  g_menu_remove_all (view->launch_items);
  append_action (view->launch_items, mesh_tr_context ("MainWindow|", "Launch Offline"), "offline");
  if (MESH_IS_MINECRAFT_INSTANCE (view->instance))
    append_action (view->launch_items, mesh_tr_context ("MainWindow|", "Launch Demo"), "demo");
  if (g_menu_model_get_n_items (G_MENU_MODEL (launch_accounts)) > 1)
    g_menu_append_submenu (view->launch_items, mesh_tr_context ("MainWindow|", "Launch As"), G_MENU_MODEL (launch_accounts));
  g_autoptr (GMenu) profilers = g_menu_new ();
  append_action (profilers, "JProfiler", "jprofiler-online");
  append_action (profilers, "JVisualVM", "jvisualvm-online");
  g_menu_append_section (view->launch_items, mesh_tr_context ("MainWindow|", "Profilers"), G_MENU_MODEL (profilers));

  g_autoptr (GMenu) offline_profilers = g_menu_new ();
  append_action (offline_profilers, "JProfiler", "jprofiler-offline");
  append_action (offline_profilers, "JVisualVM", "jvisualvm-offline");
  g_menu_append_section (view->launch_items, mesh_tr ("Offline Profilers"), G_MENU_MODEL (offline_profilers));
}

static gchar *
status_description (MainWindow *view)
{
  MeshInstance *instance = view->instance;
  if (!instance)
    return g_strdup (mesh_tr_context ("MainWindow|", "No instance selected"));

  gboolean minecraft = MESH_IS_MINECRAFT_INSTANCE (instance);
  g_autoptr (MeshComponent) component = minecraft ? mesh_pack_profile_lookup (mesh_minecraft_instance_profile (MESH_MINECRAFT_INSTANCE (instance)), "net.minecraft") : NULL;
  const gchar *version = component ? mesh_component_version (component) : NULL;
  g_autofree gchar *label = version && *version ? mesh_tr_format ("MinecraftInstance|", "Minecraft %1",
                                                                  (const gchar *[]){ version, NULL })
                                                : g_strdup (mesh_instance_description (instance));
  g_autoptr (GString) status = g_string_new (label);
  if (mesh_instance_setting_boolean (instance, "ShowGameTime"))
    {
      gboolean hours = setting_boolean (view->services->settings, "ShowGameTimeHours");
      gint64 amounts[] = { mesh_instance_last_playtime (instance), mesh_instance_total_playtime (instance) };
      const gchar *const durations[][2] = {
        { ", last played for %1", ", last played for %1 hours" },
        { ", total played for %1", ", total played for %1 hours" },
      };
      for (guint i = 0; i < G_N_ELEMENTS (amounts); ++i)
        if (amounts[i] > 0)
          {
            g_autofree gchar *amount = hours ? mesh_time_format_hours (amounts[i]) : mesh_time_format_duration (amounts[i]);
            g_autofree gchar *value = mesh_tr_format ("MinecraftInstance|", durations[i][hours], (const gchar *[]){ amount, NULL });
            g_string_append (status, value);
          }
    }
  if (mesh_instance_has_crashed (instance))
    g_string_append (status, mesh_tr_context ("MinecraftInstance|", ", has crashed."));
  return g_string_free (g_steal_pointer (&status), FALSE);
}

static void
refresh_playtime (MainWindow *view)
{
  g_autofree gchar *status = status_description (view);
  gtk_label_set_text (view->status, status);
  gtk_widget_set_tooltip_text (GTK_WIDGET (view->status), status);

  gint64 seconds = mesh_instance_list_total_playtime (view->services->instances);
  MeshSettings *settings = view->services->settings;
  gboolean hours = setting_boolean (settings, "ShowGameTimeHours");
  g_autofree gchar *duration = hours ? mesh_time_format_hours (seconds) : mesh_time_format_duration (seconds);
  g_autofree gchar *total = mesh_tr_format ("MainWindow|", hours ? "Total playtime: %1 hours" : "Total playtime: %1",
                                            (const gchar *[]){ duration, NULL });
  gboolean show_total = setting_boolean (settings, "ShowGlobalGameTime");
  adw_window_title_set_subtitle (view->title, show_total ? total : "");
  gtk_label_set_text (view->playtime, total);
  gtk_widget_set_visible (GTK_WIDGET (view->playtime), show_total);
}

static gboolean
playtime_tick (gpointer data)
{
  MainWindow *view = data;
  if (gtk_widget_get_mapped (GTK_WIDGET (view->window)))
    refresh_playtime (view);
  return G_SOURCE_CONTINUE;
}

static void
refresh_instance (MainWindow *view)
{
  MeshInstance *instance = view->instance;
  gboolean running = instance && mesh_instance_is_running (instance);
  gboolean launchable = instance && mesh_instance_can_launch (instance);
  gboolean editable = instance && mesh_instance_can_edit (instance);
  gboolean exportable = instance && mesh_instance_can_export (instance);
  gboolean minecraft = MESH_IS_MINECRAFT_INSTANCE (instance);
  for (guint i = 0; i < G_N_ELEMENTS (instance_entries); ++i)
    enable_action (view, instance_entries[i].name, instance && !running);
  const gchar *const available_while_running[] = { "edit", "notes", "worlds", "screenshots", "instance-settings",
                                                   "instance-folder", "game-folder", "instance-mods-folder", "config-folder" };
  for (guint i = 0; i < G_N_ELEMENTS (available_while_running); ++i)
    enable_action (view, available_while_running[i], editable);
  enable_action (view, "mods", minecraft && editable);
  enable_action (view, "instance-settings", minecraft && editable);
  enable_action (view, "launch", running || launchable);
  enable_action (view, "offline", !running && launchable);
  enable_action (view, "launch-as", !running && launchable);
  g_autofree gchar *jprofiler_path = setting_string (view->services->settings, "JProfilerPath");
  g_autofree gchar *visualvm_path = setting_string (view->services->settings, "JVisualVMPath");
  gboolean jprofiler = !running && launchable && mesh_jprofiler_check (jprofiler_path, NULL);
  gboolean visualvm = !running && launchable && mesh_jvisualvm_check (visualvm_path, NULL);
  enable_action (view, "jprofiler-online", jprofiler);
  enable_action (view, "jprofiler-offline", jprofiler);
  enable_action (view, "jvisualvm-online", visualvm);
  enable_action (view, "jvisualvm-offline", visualvm);
  enable_action (view, "demo", !running && launchable && minecraft && mesh_minecraft_instance_supports_demo (MESH_MINECRAFT_INSTANCE (instance)));
  enable_action (view, "export", !running && exportable);
  enable_action (view, "export-modrinth", !running && exportable && minecraft);
  enable_action (view, "export-curseforge", !running && exportable && minecraft);
  adw_split_button_set_menu_model (ADW_SPLIT_BUTTON (view->launch), !running && launchable ? G_MENU_MODEL (view->launch_items) : NULL);
  gboolean can_launch = running || launchable;
  const gchar *launch_hint = running ? mesh_tr_context ("MainWindow|", "Kill the running instance.")
                                     : mesh_tr_context ("MainWindow|", "Launch the selected instance.");
  const gchar *launch_label = running ? mesh_tr ("Stop") : mesh_tr_context ("MainWindow|", "Launch");
  adw_split_button_set_label (ADW_SPLIT_BUTTON (view->launch), launch_label);
  gtk_button_set_icon_name (GTK_BUTTON (view->compact_launch),
                            running ? "media-playback-stop-symbolic" : "media-playback-start-symbolic");
  gtk_accessible_update_property (GTK_ACCESSIBLE (view->compact_launch), GTK_ACCESSIBLE_PROPERTY_LABEL, launch_label, -1);
  GtkWidget *launch_buttons[] = { view->launch, view->compact_launch };
  for (guint i = 0; i < G_N_ELEMENTS (launch_buttons); ++i)
    {
      GtkWidget *button = launch_buttons[i];
      gtk_widget_set_sensitive (button, can_launch);
      gtk_widget_set_tooltip_text (button, launch_hint);
      gtk_widget_remove_css_class (button, running ? "suggested-action" : "destructive-action");
      gtk_widget_add_css_class (button, running ? "destructive-action" : "suggested-action");
    }
  enable_action (view, "instance-menu", instance != NULL);
  gtk_widget_set_sensitive (GTK_WIDGET (view->instance_menu), instance != NULL);
  gboolean empty = g_list_model_get_n_items (mesh_instance_list_model (view->services->instances)) == 0;
  gtk_widget_set_visible (view->empty, empty);
  gtk_widget_set_sensitive (GTK_WIDGET (view->search_button), !empty);
  enable_action (view, "search", !empty);
  if (empty)
    gtk_search_bar_set_search_mode (view->search, FALSE);
  refresh_playtime (view);
  refresh_accounts (view);
}

static void
instance_changed (MeshInstance *instance, MainWindow *view)
{
  (void) instance;
  refresh_instance (view);
}

static void
running_changed (MeshInstance *instance, gboolean running, MainWindow *view)
{
  (void) instance;
  (void) running;
  refresh_instance (view);
}

static void
selected (GtkWidget *widget, MeshInstance *instance, gpointer data)
{
  (void) widget;
  MainWindow *view = data;
  if (instance != view->instance)
    {
      clear_instance (view);
      if (instance)
        {
          view->instance = g_object_ref (instance);
          view->instance_changed = g_signal_connect (instance, "properties-changed", G_CALLBACK (instance_changed), view);
          view->running_changed = g_signal_connect (instance, "running-status-changed", G_CALLBACK (running_changed), view);
        }
    }
  write_setting (view->services->settings, "SelectedInstance", g_variant_new_string (instance ? mesh_instance_id (instance) : ""), NULL);
  refresh_instance (view);
}

static void
activated (GtkWidget *widget, MeshInstance *instance, gpointer data)
{
  (void) widget;
  MainWindow *view = data;
  if (mesh_instance_can_launch (instance) && !mesh_instance_is_running (instance))
    mesh_application_launch (view->app, instance, view->window, TRUE, FALSE, NULL, NULL, NULL);
  else if (mesh_instance_is_running (instance))
    mesh_application_show_instance (view->app, instance, "console");
}

static void
context_menu (GtkWidget *widget, MeshInstance *instance, const gchar *group, GtkWidget *anchor, const GdkRectangle *at, gpointer data)
{
  (void) widget;
  MainWindow *view = data;
  g_autoptr (GMenu) model = g_menu_new ();
  if (instance)
    g_set_object (&model, view->instance_items);
  else
    {
      if (group)
        append_target (model, mesh_tr_context ("MainWindow|", "Create instance"), "add-group", group, NULL);
      else
        append_action (model, mesh_tr_context ("MainWindow|", "Create instance"), "add");
      if (group && *group)
        {
          g_autofree gchar *label = mesh_tr_format ("MainWindow|", "Delete group '%1'", (const gchar *[]){ group, NULL });
          append_target (model, label, "delete-group", group, NULL);
        }
    }
  GtkWidget *menu = gtk_popover_menu_new_from_model (G_MENU_MODEL (model));
  gtk_widget_set_parent (menu, anchor);
  gtk_popover_set_pointing_to (GTK_POPOVER (menu), at);
  g_signal_connect (menu, "closed", G_CALLBACK (mesh_gui_remove_closed_popover), NULL);
  gtk_popover_popup (GTK_POPOVER (menu));
}

static void
files_dropped (GtkWidget *widget, GSList *files, gpointer data)
{
  (void) widget;
  if (!files)
    return;
  GFile *file = files->data;
  g_autofree gchar *value = g_file_is_native (file) ? g_file_get_path (file) : g_file_get_uri (file);
  add_instance (data, value, NULL);
}

static const gint sizes[] = { 16, 22, 32, 48, 64, 80, 96, 112, 128, 144, 160, 176, 192, 208, 224, 240, 256 };

static void
apply_zoom (MainWindow *view, gint step, gboolean save)
{
  step = CLAMP (step, 0, (gint) G_N_ELEMENTS (sizes) - 1);
  view->zoom_sync = TRUE;
  gtk_range_set_value (GTK_RANGE (view->zoom), step);
  view->zoom_sync = FALSE;
  mesh_instance_view_set_icon_size (view->view, sizes[step]);
  g_autofree gchar *size = g_strdup_printf ("%d", sizes[step]);
  g_autofree gchar *hint = mesh_tr_format ("MainWindow|", "Size: %1 pixels", (const gchar *[]){ size, NULL });
  gtk_widget_set_tooltip_text (view->zoom, hint);
  if (save)
    write_setting (view->services->settings, "InstanceIconSize", g_variant_new_int32 (sizes[step]), NULL);
}

static void
zoom_changed (GtkRange *range, MainWindow *view)
{
  if (!view->zoom_sync)
    apply_zoom (view, gtk_range_get_value (range), TRUE);
}

static void
zoom (GtkWidget *widget, gint delta, gpointer data)
{
  (void) widget;
  MainWindow *view = data;
  apply_zoom (view, (gint) gtk_range_get_value (GTK_RANGE (view->zoom)) + delta, TRUE);
}

static gboolean
key_pressed (GtkEventControllerKey *controller, guint key, guint hardware, GdkModifierType modifiers, MainWindow *view)
{
  (void) controller;
  (void) hardware;
  if (modifiers & GDK_CONTROL_MASK)
    {
      if (key == GDK_KEY_plus || key == GDK_KEY_equal || key == GDK_KEY_minus || key == GDK_KEY_KP_Add || key == GDK_KEY_KP_Subtract)
        {
          zoom (view->view, key == GDK_KEY_minus || key == GDK_KEY_KP_Subtract ? -1 : 1, view);
          return TRUE;
        }
    }
  return FALSE;
}

static void
accounts_changed (GListModel *model, guint position, guint removed, guint added, GtkWindow *window)
{
  (void) model;
  (void) position;
  (void) removed;
  (void) added;
  refresh_accounts (view_for (window));
}

static void
default_account_changed (MeshAccountList *accounts, GtkWindow *window)
{
  (void) accounts;
  refresh_accounts (view_for (window));
}

static void
refresh_news (MainWindow *view)
{
  MeshNewsChecker *news = view->services->news;
  g_autoptr (MeshNewsEntry) entry = news ? g_list_model_get_item (mesh_news_checker_items (news), 0) : NULL;
  const gchar *label = news && mesh_news_checker_loading (news) ? mesh_tr_context ("MainWindow|", "Loading news...") : entry ? mesh_news_entry_title (entry)
                                                                                                                             : mesh_tr_context ("MainWindow|", "No news available.");
  g_menu_remove_all (view->news_items);
  if (entry)
    append_action (view->news_items, label, "news");
  append_action (view->news_items, mesh_tr ("News"), "more-news");
}

static void
news_loaded (MeshNewsChecker *news, GtkWindow *window)
{
  (void) news;
  refresh_news (view_for (window));
}

static void
news_failed (MeshNewsChecker *news, const gchar *message, GtkWindow *window)
{
  (void) message;
  news_loaded (news, window);
}

static void next_notification (MainWindow *view);

static void
notification_closed (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) source;
  g_autoptr (PendingAction) pending = data;
  MainWindow *view = view_for (pending->window);
  if (mesh_notification_dialog_finish (result, NULL) && !view->closed)
    {
      MeshSettings *settings = view->services->settings;
      g_autofree gchar *shown = setting_string (settings, "ShownNotifications");
      g_autofree gchar *updated = *shown ? g_strconcat (shown, ",", pending->group, NULL) : g_strdup (pending->group);
      write_setting (settings, "ShownNotifications", g_variant_new_string (updated), NULL);
    }
  view->notifying = FALSE;
  next_notification (view);
}

static void
next_notification (MainWindow *view)
{
  if (view->closed || view->notifying || !view->services->notifications)
    return;
  GListModel *list = mesh_notification_checker_entries (view->services->notifications);
  g_autofree gchar *setting = setting_string (view->services->settings, "ShownNotifications");
  g_auto (GStrv) shown = g_strsplit (setting, ",", -1);
  while (view->notification_index < g_list_model_get_n_items (list))
    {
      g_autoptr (MeshNotificationEntry) entry = g_list_model_get_item (list, view->notification_index++);
      g_autofree gchar *key = g_strdup_printf ("%d", mesh_notification_entry_id (entry));
      if (g_strv_contains ((const gchar *const *) shown, key))
        continue;
      PendingAction *pending = pending_new (view);
      pending->group = g_steal_pointer (&key);
      view->notifying = TRUE;
      mesh_notification_dialog_choose (GTK_WIDGET (view->window), entry, view->cancel, notification_closed, pending);
      break;
    }
}

static void
notifications_loaded (MeshNotificationChecker *checker, GtkWindow *window)
{
  (void) checker;
  MainWindow *view = view_for (window);
  view->notification_index = 0;
  next_notification (view);
}

static void
icon_updated (MeshIconList *icons, const gchar *key, GtkWindow *window)
{
  (void) icons;
  (void) key;
  refresh_instance (view_for (window));
}

static void
list_changed (MeshInstanceList *list, GtkWindow *window)
{
  (void) list;
  refresh_instance (view_for (window));
}

static void
select_requested (MeshInstanceList *list, const gchar *id, GtkWindow *window)
{
  (void) list;
  mesh_main_window_select (window, id);
}

static void
make_menu_bar (MainWindow *view)
{
  g_autoptr (GMenu) menu = g_menu_new ();
  g_autoptr (GMenu) file = g_menu_new ();
  g_autoptr (GMenu) edit = g_menu_new ();
  g_autoptr (GMenu) instance = g_menu_new ();
  g_autoptr (GMenu) appearance = g_menu_new ();
  g_autoptr (GMenu) folders_menu = g_menu_new ();
  const MenuEntry file_items[] = {
    { "add", mesh_tr_context_noop ("MainWindow|", "Add Instance") },
    { "launch", mesh_tr_context_noop ("MainWindow|", "Launch") },
    { "offline", mesh_tr_context_noop ("MainWindow|", "Launch Offline") },
    { "edit", mesh_tr_context_noop ("MainWindow|", "Edit Instance") },
    { "group", mesh_tr_context_noop ("MainWindow|", "Change Group") },
    { "instance-folder", mesh_tr_context_noop ("MainWindow|", "Instance Folder") },
    { "export", mesh_tr_context_noop ("MainWindow|", "Export Instance") },
    { "copy", mesh_tr_context_noop ("MainWindow|", "Copy Instance") },
    { "delete", mesh_tr_context_noop ("MainWindow|", "Delete") },
    { "shortcut", mesh_tr_context_noop ("MainWindow|", "Create Shortcut") },
    { "settings", mesh_tr_context_noop ("MainWindow|", "Settings") },
  };
  const MenuEntry edit_items[] = { { "rename", mesh_tr_context_noop ("MainWindow|", "Rename Instance") }, { "icon", mesh_tr_context_noop ("MainWindow|", "Change Icon") } };
  const MenuEntry instance_items[] = {
    { "instance-settings", mesh_tr_context_noop ("MainWindow|", "Instance Settings") },
    { "notes", mesh_tr_context_noop ("MainWindow|", "Edit Notes") },
    { "mods", mesh_tr_context_noop ("MainWindow|", "View Mods") },
    { "worlds", mesh_tr_context_noop ("MainWindow|", "View Worlds") },
    { "screenshots", mesh_tr_context_noop ("MainWindow|", "Manage Screenshots") },
    { "game-folder", mesh_tr_context_noop ("MainWindow|", "Minecraft Folder") },
    { "instance-mods-folder", mesh_tr_context_noop ("MainWindow|", "Mods Folder") },
    { "config-folder", mesh_tr_context_noop ("MainWindow|", "Config Folder") },
  };
  append_items (file, file_items, G_N_ELEMENTS (file_items));
  append_items (edit, edit_items, G_N_ELEMENTS (edit_items));
  append_items (instance, instance_items, G_N_ELEMENTS (instance_items));
  append_items (folders_menu, mac_folders, G_N_ELEMENTS (mac_folders));
  g_menu_append_submenu (menu, mesh_tr_context ("MainWindow|", "File"), G_MENU_MODEL (file));
  g_menu_append_submenu (menu, mesh_tr_context ("MainWindow|", "Edit"), G_MENU_MODEL (edit));
  g_menu_append_submenu (menu, mesh_tr_context ("MainWindow|", "Instance"), G_MENU_MODEL (instance));
  g_menu_append_submenu (menu, mesh_tr_context ("MainWindow|", "View"), G_MENU_MODEL (appearance));
  g_menu_append_submenu (menu, mesh_tr_context ("MainWindow|", "Folders"), G_MENU_MODEL (folders_menu));
  g_menu_append_submenu (menu, mesh_tr_context ("MainWindow|", "Accounts"), G_MENU_MODEL (view->account_items));
  g_menu_append_submenu (menu, mesh_tr_context ("MainWindow|", "Help"), G_MENU_MODEL (view->help));
  mesh_mac_menu_bar_update (view->services->gtk, view->services->settings, G_MENU_MODEL (menu));
}

static void
make_menus (MainWindow *view)
{
  gtk_menu_button_set_menu_model (view->menu_button, NULL);
  gtk_menu_button_set_menu_model (view->instance_menu, NULL);
  g_menu_remove_all (view->help);
  g_menu_remove_all (view->primary_menu);
  g_autoptr (GMenu) library = g_menu_new ();
  g_menu_append_submenu (library, mesh_tr_context ("MainWindow|", "Accounts"), G_MENU_MODEL (view->account_items));
  append_action (library, mesh_tr_context ("MainWindow|", "View Instance Folder"), "instances-folder");
  append_action (library, mesh_tr_context ("MainWindow|", "View Central Mods Folder"), "central-mods");
  g_menu_append_section (view->primary_menu, NULL, G_MENU_MODEL (library));
  if (view->services->news)
    g_menu_append_section (view->primary_menu, NULL, G_MENU_MODEL (view->news_items));
  g_autoptr (GMenu) community = g_menu_new ();
  if (*mesh_build_config.bug_tracker_url)
    append_themed (view, community, mesh_tr_context ("MainWindow|", "Report a Bug"), "bug", "bug");
  if (*mesh_build_config.discord_url)
    append_themed (view, community, mesh_tr_context ("MainWindow|", "Discord"), "discord", "discord");
  if (*mesh_build_config.subreddit_url)
    append_themed (view, community, mesh_tr_context ("MainWindow|", "Reddit"), "reddit", "reddit-alien");
  if (*mesh_build_config.patreon_url)
    {
      g_autofree gchar *support = mesh_tr_format ("MainWindow|", "Support %1", (const gchar *[]){ mesh_build_config.launcher_name, NULL });
      append_action (community, support, "support");
    }
  if (g_menu_model_get_n_items (G_MENU_MODEL (community)))
    {
      g_menu_append_section (view->primary_menu, NULL, G_MENU_MODEL (community));
      g_menu_append_section (view->help, NULL, G_MENU_MODEL (community));
    }
  g_autofree gchar *about = mesh_tr_format ("MainWindow|", "About %1", (const gchar *[]){ mesh_build_config.launcher_name, NULL });
  g_autoptr (GMenu) standard = g_menu_new ();
  g_menu_append (standard, mesh_tr_context ("MainWindow|", "Preferences"), "app.preferences");
  append_action (standard, mesh_tr_context ("MainWindow|", "Keyboard Shortcuts"), "shortcuts");
  append_action (standard, mesh_tr_context ("MainWindow|", "Help"), "help");
  append_action (standard, about, "about");
  g_menu_append_section (view->primary_menu, NULL, G_MENU_MODEL (standard));
  append_action (view->help, mesh_tr_context ("MainWindow|", "Help"), "help");
  append_themed (view, view->help, about, "about", "about");
  const gchar *menu_label = mesh_tr_context ("MainWindow|", "Main Menu");
  gtk_widget_set_tooltip_text (GTK_WIDGET (view->menu_button), menu_label);
  gtk_accessible_update_property (GTK_ACCESSIBLE (view->menu_button), GTK_ACCESSIBLE_PROPERTY_LABEL, menu_label, -1);
  const gchar *add_label = mesh_tr_context ("MainWindow|", "Add Instance");
  gtk_widget_set_tooltip_text (view->add_button, add_label);
  gtk_accessible_update_property (GTK_ACCESSIBLE (view->add_button), GTK_ACCESSIBLE_PROPERTY_LABEL, add_label, -1);
  const gchar *actions_label = mesh_tr ("Instance Actions");
  gtk_widget_set_tooltip_text (GTK_WIDGET (view->instance_menu), actions_label);
  gtk_accessible_update_property (GTK_ACCESSIBLE (view->instance_menu), GTK_ACCESSIBLE_PROPERTY_LABEL, actions_label, -1);
  const gchar *view_label = mesh_tr ("View");
  gtk_widget_set_tooltip_text (GTK_WIDGET (view->view_menu), view_label);
  gtk_accessible_update_property (GTK_ACCESSIBLE (view->view_menu), GTK_ACCESSIBLE_PROPERTY_LABEL, view_label, -1);
  const gchar *edit_label = mesh_tr_context ("MainWindow|", "Edit Instance");
  gtk_widget_set_tooltip_text (view->edit, edit_label);
  gtk_accessible_update_property (GTK_ACCESSIBLE (view->edit), GTK_ACCESSIBLE_PROPERTY_LABEL, edit_label, -1);

  g_menu_remove_all (view->instance_items);
  g_menu_remove_all (view->export_items);
  append_action (view->export_items, mesh_build_config.launcher_name, "export");
  append_action (view->export_items, mesh_tr_context ("MainWindow|", "Modrinth Pack"), "export-modrinth");
  append_action (view->export_items, mesh_tr_context ("MainWindow|", "CurseForge Pack"), "export-curseforge");
  const guint sections[] = { 0, 3, 5, 10, 13, G_N_ELEMENTS (instance_entries) };
  for (guint i = 1; i < G_N_ELEMENTS (sections); ++i)
    {
      g_autoptr (GMenu) section = g_menu_new ();
      for (guint j = sections[i - 1]; j < sections[i]; ++j)
        {
          const MenuEntry *entry = &instance_entries[j];
          if (g_str_equal (entry->name, "offline"))
            g_menu_append_submenu (section, mesh_tr ("Launch Options"), G_MENU_MODEL (view->launch_items));
          else if (g_str_equal (entry->name, "export"))
            g_menu_append_submenu (section, mesh_tr_context ("MainWindow|", entry->label), G_MENU_MODEL (view->export_items));
          else if (g_str_equal (entry->name, "copy"))
            append_themed (view, section, mesh_tr_context ("MainWindow|", entry->label), entry->name, "copy");
          else
            append_action (section, mesh_tr_context ("MainWindow|", entry->label), entry->name);
        }
      g_menu_append_section (view->instance_items, NULL, G_MENU_MODEL (section));
    }
  gtk_menu_button_set_menu_model (view->menu_button, G_MENU_MODEL (view->primary_menu));
  gtk_menu_button_set_menu_model (view->instance_menu, G_MENU_MODEL (view->instance_items));
  make_menu_bar (view);
}

static void
settings_changed (MeshSettings *settings, MeshSetting *setting, GVariant *value, GtkWindow *window)
{
  (void) settings;
  (void) value;
  const gchar *key = mesh_setting_id (setting);
  if (g_str_equal (key, "MacNativeMenuBar"))
    make_menu_bar (view_for (window));
  else if (g_str_equal (key, "ShowGlobalGameTime") || g_str_equal (key, "ShowGameTimeHours") ||
           g_str_equal (key, "ShowGameTime") || g_str_equal (key, "InstSortMode"))
    mesh_main_window_refresh (window);
}

static void
settings_reset (MeshSettings *settings, MeshSetting *setting, GtkWindow *window)
{
  settings_changed (settings, setting, NULL, window);
}

static GtkWidget *
view_popover (MainWindow *view)
{
  GtkWidget *popover = gtk_popover_new ();
  GtkWidget *content = gtk_box_new (GTK_ORIENTATION_VERTICAL, 12);
  gtk_widget_set_margin_top (content, 6);
  gtk_widget_set_margin_bottom (content, 6);
  gtk_widget_set_margin_start (content, 6);
  gtk_widget_set_margin_end (content, 6);

  GtkWidget *label = gtk_label_new (mesh_tr ("Icon Size"));
  gtk_label_set_xalign (GTK_LABEL (label), 0);
  gtk_widget_add_css_class (label, "heading");
  gtk_box_append (GTK_BOX (content), label);
  view->zoom = gtk_scale_new_with_range (GTK_ORIENTATION_HORIZONTAL, 0, G_N_ELEMENTS (sizes) - 1, 1);
  gtk_scale_set_draw_value (GTK_SCALE (view->zoom), FALSE);
  gtk_widget_set_size_request (view->zoom, 180, -1);
  gtk_accessible_update_relation (GTK_ACCESSIBLE (view->zoom), GTK_ACCESSIBLE_RELATION_LABELLED_BY, label, NULL, -1);
  gtk_box_append (GTK_BOX (content), view->zoom);

  view->status = GTK_LABEL (gtk_label_new (NULL));
  gtk_label_set_xalign (view->status, 0);
  gtk_label_set_wrap (view->status, TRUE);
  gtk_label_set_max_width_chars (view->status, 32);
  gtk_widget_add_css_class (GTK_WIDGET (view->status), "dim-label");
  gtk_box_append (GTK_BOX (content), GTK_WIDGET (view->status));
  view->playtime = GTK_LABEL (gtk_label_new (NULL));
  gtk_widget_set_name (GTK_WIDGET (view->playtime), "library-playtime");
  gtk_label_set_xalign (view->playtime, 0);
  gtk_box_append (GTK_BOX (content), GTK_WIDGET (view->playtime));
  gtk_popover_set_child (GTK_POPOVER (popover), content);
  return popover;
}

static GtkWidget *
main_header (MainWindow *view)
{
  AdwHeaderBar *header = ADW_HEADER_BAR (adw_header_bar_new ());
  view->title = ADW_WINDOW_TITLE (adw_window_title_new (mesh_build_config.launcher_display_name, ""));
  adw_header_bar_set_title_widget (header, GTK_WIDGET (view->title));

  view->add_button = gtk_button_new_from_icon_name ("list-add-symbolic");
  gtk_actionable_set_action_name (GTK_ACTIONABLE (view->add_button), "win.add");
  adw_header_bar_pack_start (header, view->add_button);

  view->launch = adw_split_button_new ();
  gtk_widget_set_name (view->launch, "launch-instance");
  gtk_actionable_set_action_name (GTK_ACTIONABLE (view->launch), "win.launch");
  adw_header_bar_pack_start (header, view->launch);
  view->compact_launch = gtk_button_new_from_icon_name ("media-playback-start-symbolic");
  gtk_widget_set_name (view->compact_launch, "compact-launch-instance");
  gtk_widget_set_visible (view->compact_launch, FALSE);
  gtk_actionable_set_action_name (GTK_ACTIONABLE (view->compact_launch), "win.launch");
  adw_header_bar_pack_start (header, view->compact_launch);
  view->edit = gtk_button_new_from_icon_name ("document-edit-symbolic");
  gtk_actionable_set_action_name (GTK_ACTIONABLE (view->edit), "win.edit");
  adw_header_bar_pack_start (header, view->edit);

  view->search_button = GTK_TOGGLE_BUTTON (gtk_toggle_button_new ());
  gtk_button_set_icon_name (GTK_BUTTON (view->search_button), "system-search-symbolic");
  gtk_widget_set_tooltip_text (GTK_WIDGET (view->search_button), mesh_tr ("Search Instances"));
  gtk_accessible_update_property (GTK_ACCESSIBLE (view->search_button), GTK_ACCESSIBLE_PROPERTY_LABEL,
                                  mesh_tr ("Search Instances"), -1);
  adw_header_bar_pack_start (header, GTK_WIDGET (view->search_button));

  view->menu_button = GTK_MENU_BUTTON (gtk_menu_button_new ());
  gtk_menu_button_set_icon_name (view->menu_button, "open-menu-symbolic");
  adw_header_bar_pack_end (header, GTK_WIDGET (view->menu_button));

  view->view_menu = GTK_MENU_BUTTON (gtk_menu_button_new ());
  gtk_widget_set_name (GTK_WIDGET (view->view_menu), "library-view-menu");
  gtk_menu_button_set_icon_name (view->view_menu, "view-grid-symbolic");
  gtk_menu_button_set_popover (view->view_menu, view_popover (view));
  adw_header_bar_pack_end (header, GTK_WIDGET (view->view_menu));

  view->instance_menu = GTK_MENU_BUTTON (gtk_menu_button_new ());
  gtk_menu_button_set_icon_name (view->instance_menu, "view-more-symbolic");
  adw_header_bar_pack_end (header, GTK_WIDGET (view->instance_menu));
  return GTK_WIDGET (header);
}

static void
theme_applied (MeshThemeManager *themes, GtkWindow *window)
{
  (void) themes;
  MainWindow *view = view_for (window);
  if (view->closed)
    return;
  make_menus (view);
  refresh_accounts (view);
}

static void
add_actions (MainWindow *view)
{
  const gchar *actions[] = { "add", "settings", "accounts", "news", "more-news", "about", "bug", "discord", "reddit", "support",
                             "show-menu", "shortcuts", "help", "close", "instance-menu", "search",
                             "reload", "logs", "instance-settings", "instance-mods-folder", "demo", "export-modrinth", "export-curseforge",
                             "jprofiler-online", "jprofiler-offline", "jvisualvm-online", "jvisualvm-offline" };
  const gchar *targets[] = { "add-group", "delete-group", "launch-as" };
  GActionMap *map = G_ACTION_MAP (view->window);
  for (guint i = 0; i < G_N_ELEMENTS (actions) + G_N_ELEMENTS (instance_entries) + G_N_ELEMENTS (folders); ++i)
    {
      const gchar *name = i < G_N_ELEMENTS (actions) ? actions[i] : i < G_N_ELEMENTS (actions) + G_N_ELEMENTS (instance_entries) ? instance_entries[i - G_N_ELEMENTS (actions)].name
                                                                                                                                 : folders[i - G_N_ELEMENTS (actions) - G_N_ELEMENTS (instance_entries)].action;
      g_autoptr (GSimpleAction) action = g_simple_action_new (name, NULL);
      g_signal_connect (action, "activate", G_CALLBACK (activate), view);
      g_action_map_add_action (map, G_ACTION (action));
    }
  for (guint i = 0; i < G_N_ELEMENTS (targets); ++i)
    {
      g_autoptr (GSimpleAction) action = g_simple_action_new (targets[i], G_VARIANT_TYPE_STRING);
      g_signal_connect (action, "activate", G_CALLBACK (activate), view);
      g_action_map_add_action (map, G_ACTION (action));
    }
  g_autoptr (GSimpleAction) account = g_simple_action_new_stateful ("account", G_VARIANT_TYPE_STRING, g_variant_new_string (""));
  g_signal_connect (account, "activate", G_CALLBACK (activate), view);
  g_action_map_add_action (map, G_ACTION (account));
}

static gboolean
close_requested (GtkWindow *window, MainWindow *view)
{
  view->closed = TRUE;
  g_cancellable_cancel (view->cancel);
  mesh_gui_save_window_geometry (window, view->services->settings, "MainWindowGeometry", NULL);
  return FALSE;
}

static void
language_changed (MeshTranslationsModel *model, const gchar *language, GtkWindow *window)
{
  (void) model;
  (void) language;
  MainWindow *view = view_for (window);
  make_menus (view);
  refresh_instance (view);
  refresh_news (view);
}

static void
search_changed (GtkSearchEntry *entry, MainWindow *view)
{
  if (gtk_search_bar_get_search_mode (view->search))
    mesh_instance_view_set_search (view->view, gtk_editable_get_text (GTK_EDITABLE (entry)));
}

static void
search_mode_changed (GtkSearchBar *search, GParamSpec *property, MainWindow *view)
{
  (void) property;
  if (!gtk_search_bar_get_search_mode (search))
    mesh_instance_view_set_search (view->view, "");
}

GtkWindow *
mesh_main_window_new (MeshApplication *app, const MeshServices *services)
{
  GtkWindow *window = GTK_WINDOW (adw_application_window_new (services->gtk));
  gtk_application_window_set_show_menubar (GTK_APPLICATION_WINDOW (window), FALSE);
  gtk_window_set_title (window, mesh_build_config.launcher_display_name);
  mesh_gui_set_window_theme (window, services->themes);
  gtk_widget_set_name (GTK_WIDGET (window), "MainWindow");
  gtk_window_set_default_size (window, 800, 600);
  gtk_window_set_icon_name (window, mesh_desktop_application_id ());
  mesh_gui_restore_window_geometry (window, services->settings, "MainWindowGeometry");
  MainWindow *view = g_new0 (MainWindow, 1);
  view->app = app;
  view->services = services;
  view->window = window;
  view->cancel = g_cancellable_new ();
  view->account_items = g_menu_new ();
  view->launch_items = g_menu_new ();
  view->export_items = g_menu_new ();
  view->news_items = g_menu_new ();
  view->instance_items = g_menu_new ();
  view->help = g_menu_new ();
  view->primary_menu = g_menu_new ();
  g_object_set_data_full (G_OBJECT (window), "mesh-main-window", view, view_free);
  add_actions (view);

  GtkWidget *layout = adw_toolbar_view_new ();
  GtkWidget *header = main_header (view);
  adw_toolbar_view_add_top_bar (ADW_TOOLBAR_VIEW (layout), header);

  view->view = mesh_instance_view_new (services->instances, services->icons, services->themes);
  const MeshInstanceViewCallbacks callbacks = { selected, activated, context_menu, files_dropped, zoom, view };
  mesh_instance_view_set_callbacks (view->view, &callbacks);
  view->empty = adw_status_page_new ();
  gtk_widget_set_name (view->empty, "empty-library");
  adw_status_page_set_icon_name (ADW_STATUS_PAGE (view->empty), "applications-games-symbolic");
  adw_status_page_set_title (ADW_STATUS_PAGE (view->empty), mesh_tr ("No Instances"));
  GtkWidget *add = gtk_button_new_with_label (mesh_tr_context ("MainWindow|", "Add Instance"));
  gtk_widget_set_halign (add, GTK_ALIGN_CENTER);
  gtk_widget_add_css_class (add, "suggested-action");
  gtk_actionable_set_action_name (GTK_ACTIONABLE (add), "win.add");
  adw_status_page_set_child (ADW_STATUS_PAGE (view->empty), add);
  gtk_overlay_add_overlay (GTK_OVERLAY (view->view), view->empty);

  view->search = GTK_SEARCH_BAR (gtk_search_bar_new ());
  GtkWidget *search_entry = gtk_search_entry_new ();
  g_object_set (search_entry, "placeholder-text", mesh_tr ("Search Instances"), NULL);
  gtk_search_bar_set_child (view->search, search_entry);
  gtk_search_bar_connect_entry (view->search, GTK_EDITABLE (search_entry));
  g_object_bind_property (view->search_button, "active", view->search, "search-mode-enabled",
                          G_BINDING_BIDIRECTIONAL | G_BINDING_SYNC_CREATE);
  g_signal_connect (search_entry, "search-changed", G_CALLBACK (search_changed), view);
  g_signal_connect (view->search, "notify::search-mode-enabled", G_CALLBACK (search_mode_changed), view);
  adw_toolbar_view_add_top_bar (ADW_TOOLBAR_VIEW (layout), GTK_WIDGET (view->search));

  AdwBreakpoint *narrow = adw_breakpoint_new (adw_breakpoint_condition_parse ("max-width: 520sp or max-width: 520px"));
  adw_breakpoint_add_setters (narrow, G_OBJECT (view->edit), "visible", FALSE,
                              G_OBJECT (view->launch), "visible", FALSE,
                              G_OBJECT (view->compact_launch), "visible", TRUE,
                              G_OBJECT (header), "show-title", FALSE, NULL);
  gtk_widget_set_size_request (GTK_WIDGET (window), 360, 300);
  adw_application_window_add_breakpoint (ADW_APPLICATION_WINDOW (window), narrow);
  adw_toolbar_view_set_content (ADW_TOOLBAR_VIEW (layout), view->view);
  adw_application_window_set_content (ADW_APPLICATION_WINDOW (window), layout);
  theme_applied (services->themes, window);
  gint saved_size = setting_integer (services->settings, "InstanceIconSize");
  gint size = CLAMP (saved_size, sizes[0], sizes[G_N_ELEMENTS (sizes) - 1]);
  gint initial = 0;
  for (guint i = 1; i < G_N_ELEMENTS (sizes); ++i)
    if (ABS (sizes[i] - size) < ABS (sizes[initial] - size))
      initial = (gint) i;
  apply_zoom (view, initial, saved_size != sizes[initial]);
  g_signal_connect (view->zoom, "value-changed", G_CALLBACK (zoom_changed), view);
  g_autofree gchar *id = setting_string (services->settings, "SelectedInstance");
  mesh_main_window_select (window, id);
  mesh_main_window_refresh (window);
  view->playtime_timer = g_timeout_add_seconds (1, playtime_tick, view);

#ifdef __APPLE__
  const gchar *new_instance = "<Meta>n", *close_window = "<Meta>w", *shortcuts = "<Meta>question";
#else
  const gchar *new_instance = "<Control>n", *close_window = "<Control>w", *shortcuts = "<Control>question";
#endif
  const struct
  {
    const gchar *action, *accelerator;
  } keys_for_action[] = {
    { "win.add", new_instance },
    { "win.close", close_window },
    { "win.shortcuts", shortcuts },
    { "win.search", "<Primary>f" },
    { "win.help", "F1" },
    { "win.show-menu", "F10" },
    { "win.instance-menu", "F9" },
    { "win.reload", "F5" },
    { "win.rename", "F2" },
  };
  for (guint i = 0; i < G_N_ELEMENTS (keys_for_action); ++i)
    gtk_application_set_accels_for_action (services->gtk, keys_for_action[i].action,
                                           (const gchar *[]){ keys_for_action[i].accelerator, NULL });
  GtkEventController *keys = gtk_event_controller_key_new ();
  g_signal_connect (keys, "key-pressed", G_CALLBACK (key_pressed), view);
  gtk_widget_add_controller (GTK_WIDGET (window), keys);
  g_signal_connect_object (services->themes, "applied", G_CALLBACK (theme_applied), window, 0);
  g_signal_connect (window, "close-request", G_CALLBACK (close_requested), view);
  g_signal_connect_object (services->settings, "setting-changed", G_CALLBACK (settings_changed), window, 0);
  g_signal_connect_object (services->settings, "setting-reset", G_CALLBACK (settings_reset), window, 0);
  g_signal_connect_object (services->translations, "language-changed", G_CALLBACK (language_changed), window, 0);
  g_signal_connect_object (services->icons, "icon-updated", G_CALLBACK (icon_updated), window, 0);
  g_signal_connect_object (mesh_account_list_model (services->accounts), "items-changed", G_CALLBACK (accounts_changed), window, 0);
  g_signal_connect_object (services->accounts, "default-account-changed", G_CALLBACK (default_account_changed), window, 0);
  g_signal_connect_object (services->instances, "instances-changed", G_CALLBACK (list_changed), window, 0);
  g_signal_connect_object (services->instances, "instance-selected", G_CALLBACK (select_requested), window, 0);
  if (services->news)
    {
      g_signal_connect_object (services->news, "news-loaded", G_CALLBACK (news_loaded), window, 0);
      g_signal_connect_object (services->news, "news-loading-failed", G_CALLBACK (news_failed), window, 0);
      mesh_news_checker_reload_async (services->news, view->cancel, NULL, NULL);
      refresh_news (view);
    }
  if (services->notifications)
    {
      g_signal_connect_object (services->notifications, "notification-check-finished", G_CALLBACK (notifications_loaded), window, 0);
      mesh_notification_checker_check_async (services->notifications, view->cancel, NULL, NULL);
    }
  return window;
}

void
mesh_main_window_select (GtkWindow *window, const gchar *id)
{
  if (id && *id)
    mesh_instance_view_select (view_for (window)->view, id);
}

void
mesh_main_window_refresh (GtkWindow *window)
{
  MainWindow *view = view_for (window);
  g_autofree gchar *sort = setting_string (view->services->settings, "InstSortMode");
  mesh_instance_view_set_sort (view->view, g_strcmp0 (sort, "LastLaunch") == 0);
  refresh_instance (view);
}
