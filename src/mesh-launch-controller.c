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
#include "mesh-icon-utils.h"
#include "mesh-java-common.h"
#include "mesh-launcher-runtime.h"
#include "mesh-settings-page.h"
#include "mesh-text-print.h"

#define MESH_TYPE_LAUNCH_CONTROLLER (mesh_launch_controller_get_type ())
G_DECLARE_FINAL_TYPE (MeshLaunchController, mesh_launch_controller, MESH, LAUNCH_CONTROLLER, MeshTask)

struct _MeshLaunchController
{
  MeshTask parent_instance;
  MeshApplication *app;
  const MeshServices *services;
  GWeakRef parent;
  MeshInstance *instance;
  MeshMinecraftAccount *account;
  MeshAuthSession *auth;
  MeshLaunchTask *launch;
  MeshQuickPlayTarget *target;
  MeshProfiler *profiler;
  gchar *offline_name;
  gboolean online, demo, refreshed, kill_prompt;
  gulong refresh_changed;
};

G_DEFINE_FINAL_TYPE (MeshLaunchController, mesh_launch_controller, MESH_TYPE_TASK)

static void authenticate (MeshLaunchController *self);
static void demo_name (MeshLaunchController *self, const gchar *suggestion);

static gboolean
is_active (MeshLaunchController *self)
{
  return mesh_task_state (MESH_TASK (self)) == MESH_TASK_RUNNING;
}

static GtkWindow *
parent_window (MeshLaunchController *self)
{
  GtkWindow *parent = g_weak_ref_get (&self->parent);
  if (!parent || !gtk_widget_get_visible (GTK_WIDGET (parent)))
    {
      g_clear_object (&parent);
      parent = g_object_ref (mesh_application_main (self->app, TRUE));
      g_weak_ref_set (&self->parent, parent);
    }
  return parent;
}

static gboolean
supports_demo (MeshLaunchController *self)
{
  return MESH_IS_MINECRAFT_INSTANCE (self->instance) &&
         mesh_minecraft_instance_supports_demo (MESH_MINECRAFT_INSTANCE (self->instance));
}

static void
finished (MeshTask *task, MeshLaunchController *self)
{
  switch (mesh_task_state (task))
    {
    case MESH_TASK_SUCCEEDED:
      mesh_task_succeed (MESH_TASK (self));
      break;
    case MESH_TASK_ABORTED:
      mesh_task_aborted (MESH_TASK (self));
      break;
    default:
      mesh_task_fail (MESH_TASK (self), mesh_task_error (task));
      break;
    }
}

static void
progress_requested (MeshLaunchTask *task, MeshTask *child, MeshLaunchController *self)
{
  g_autoptr (GtkWindow) parent = parent_window (self);
  mesh_progress_dialog_run_async (GTK_WIDGET (parent), child, C_ ("LaunchController|", "Stop"), mesh_task_cancellable (MESH_TASK (self)), NULL, NULL);
  mesh_launch_task_proceed (task);
}

static void
profiler_answered (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (MeshLaunchController) self = data;
  const gchar *response = adw_alert_dialog_choose_finish (ADW_ALERT_DIALOG (source), result);
  if (is_active (self))
    {
      if (g_strcmp0 (response, "launch") == 0)
        mesh_launch_task_proceed (self->launch);
      else
        mesh_task_abort (MESH_TASK (self->launch));
    }
}

static void
profiler_ready (MeshProfiler *profiler, const gchar *status, MeshLaunchController *self)
{
  (void) profiler;
  g_autofree gchar *message = mesh_format (C_ ("LaunchController|", "The game launch is delayed until you press the button. This is the right time to setup the profiler, as the profiler server is running now.\n\n%1"), (const gchar *[]){ status ? status : "", NULL });
  AdwAlertDialog *dialog = mesh_custom_message_box_new (C_ ("LaunchController|", "Waiting."), message, FALSE);
  adw_alert_dialog_add_responses (dialog, "cancel", _ ("Cancel"), "launch", C_ ("LaunchController|", "Launch"), NULL);
  adw_alert_dialog_set_default_response (dialog, "launch");
  adw_alert_dialog_set_close_response (dialog, "cancel");
  g_autoptr (GtkWindow) parent = parent_window (self);
  adw_alert_dialog_choose (dialog, GTK_WIDGET (parent), mesh_task_cancellable (MESH_TASK (self)), profiler_answered, g_object_ref (self));
}

static void
profiler_error (MeshProfiler *profiler, const gchar *message, MeshLaunchController *self)
{
  (void) profiler;
  g_autoptr (GtkWindow) parent = parent_window (self);
  g_autofree gchar *reason = mesh_format (C_ ("LaunchController|", "Couldn't start the profiler: %1"), (const gchar *[]){ message, NULL });
  mesh_custom_message_box_show (GTK_WIDGET (parent), C_ ("LaunchController|", "Error"), reason);
}

static void
request_logging (MeshLaunchTask *task, MeshLaunchController *self)
{
  (void) task;
  GtkWindow *parent = mesh_application_show_instance (self->app, self->instance, "console");
  if (parent)
    g_weak_ref_set (&self->parent, parent);
}

static void
write_launch_icons (MeshLaunchController *self)
{
  const gchar *game = mesh_instance_path (self->instance, MESH_INSTANCE_GAME_ROOT);
  if (!game || !mesh_fs_ensure_directory (game, NULL))
    return;
  g_autofree gchar *id = mesh_instance_icon (self->instance);
  g_autoptr (GdkPaintable) icon = mesh_icon_list_lookup_local (self->services->icons, id,
                                                               mesh_instance_root (self->instance), 128, 1);
  if (!icon)
    return;
  g_autofree gchar *png = g_build_filename (game, "icon.png", NULL);
  mesh_icon_save_square (icon, png, "png", NULL);
#ifdef G_OS_WIN32
  g_autofree gchar *ico = g_build_filename (game, "icon.ico", NULL);
  if (g_file_test (ico, G_FILE_TEST_IS_REGULAR))
    mesh_icon_save_square (icon, ico, "ico", NULL);
#endif
}

static void
launch_game (MeshLaunchController *self)
{
  g_autoptr (GError) error = NULL;
  if (!mesh_instance_reload (self->instance, &error))
    {
      mesh_task_fail (MESH_TASK (self), error);
      return;
    }
  self->launch = mesh_instance_create_launch_task (self->instance, G_OBJECT (self->auth), self->target);
  if (!self->launch)
    {
      mesh_task_fail_message (MESH_TASK (self), C_ ("LaunchController|", "Couldn't instantiate a launcher."));
      return;
    }
  write_launch_icons (self);
  if (self->profiler)
    {
      if (!mesh_profiler_attach (self->profiler, self->launch, &error))
        {
          mesh_task_fail (MESH_TASK (self), error);
          return;
        }
      g_signal_connect_object (self->profiler, "ready-to-launch", G_CALLBACK (profiler_ready), self, 0);
      g_signal_connect_object (self->profiler, "abort-launch", G_CALLBACK (profiler_error), self, 0);
    }

  const MeshAuthSessionData *auth = mesh_auth_session_data (self->auth);
  g_autofree gchar *mode = g_strdup_printf ("Launched instance in %s mode\n",
                                            auth->demo ? "demo" : auth->wants_online ? "online"
                                                                                     : "offline");
  g_autofree gchar *version = mesh_build_config_printable_version ();
  g_autofree gchar *header = g_strdup_printf ("%s version: %s\n\n", mesh_build_config.launcher_name, version);
  g_autoptr (MeshLaunchStep) mode_step = mesh_launch_text_line_step_new (mode, MESH_LOG_LAUNCHER);
  g_autoptr (MeshLaunchStep) header_step = mesh_launch_text_line_step_new (header, MESH_LOG_LAUNCHER);
  mesh_launch_task_prepend (self->launch, mode_step);
  mesh_launch_task_prepend (self->launch, header_step);
  g_signal_connect_object (self->launch, "finished", G_CALLBACK (finished), self, 0);
  g_signal_connect_object (self->launch, "request-progress", G_CALLBACK (progress_requested), self, 0);
  g_signal_connect_object (self->launch, "request-logging", G_CALLBACK (request_logging), self, 0);
  if (mesh_instance_setting_boolean (self->instance, "ShowConsole"))
    request_logging (self->launch, self);
  if (!mesh_task_start (MESH_TASK (self->launch)))
    mesh_task_fail_message (MESH_TASK (self), C_ ("LaunchController|", "Failed to launch."));
}

static gboolean
valid_player_name (const gchar *name)
{
  return name && *name && strlen (name) <= 16 &&
         strspn (name, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_") == strlen (name);
}

static void
demo_answered (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (MeshLaunchController) self = data;
  const gchar *response = adw_alert_dialog_choose_finish (ADW_ALERT_DIALOG (source), result);
  if (!is_active (self))
    return;
  if (g_strcmp0 (response, "ok") != 0)
    {
      mesh_task_aborted (MESH_TASK (self));
      return;
    }
  GtkEditable *entry = g_object_get_data (source, "mesh-demo-name");
  g_autofree gchar *name = g_strstrip (g_strdup (gtk_editable_get_text (entry)));
  if (!valid_player_name (name))
    demo_name (self, name);
  else
    {
      g_clear_object (&self->auth);
      self->auth = mesh_auth_session_new_demo (name);
      launch_game (self);
    }
}

static void
demo_name (MeshLaunchController *self, const gchar *suggestion)
{
  if (!supports_demo (self))
    {
      mesh_task_fail_message (MESH_TASK (self), C_ ("LaunchController|", "This Minecraft version does not support demo mode."));
      return;
    }
  AdwAlertDialog *dialog = ADW_ALERT_DIALOG (adw_alert_dialog_new (C_ ("LaunchController|", "Demo Player Name"),
                                                                   C_ ("LaunchController|", "Enter a player name using 1 to 16 letters, numbers or underscores.")));
  GtkWidget *entry = gtk_entry_new ();
  gtk_editable_set_text (GTK_EDITABLE (entry), suggestion ? suggestion : "Player");
  gtk_entry_set_max_length (GTK_ENTRY (entry), 16);
  gtk_entry_set_activates_default (GTK_ENTRY (entry), TRUE);
  adw_alert_dialog_set_extra_child (dialog, entry);
  g_object_set_data (G_OBJECT (dialog), "mesh-demo-name", entry);
  adw_alert_dialog_add_responses (dialog, "cancel", _ ("Cancel"), "ok", _ ("OK"), NULL);
  adw_alert_dialog_set_default_response (dialog, "ok");
  adw_alert_dialog_set_close_response (dialog, "cancel");
  g_autoptr (GtkWindow) parent = parent_window (self);
  adw_alert_dialog_choose (dialog, GTK_WIDGET (parent), mesh_task_cancellable (MESH_TASK (self)), demo_answered, g_object_ref (self));
}

static void
start_demo (MeshLaunchController *self)
{
  MeshMinecraftAccount *account = self->account ? self->account : mesh_account_list_default (self->services->accounts);
  const gchar *name = account ? mesh_minecraft_account_profile_name (account) : NULL;
  demo_name (self, valid_player_name (name) ? name : "Player");
}

static void
accounts_closed (GtkWindow *window, MeshLaunchController *self)
{
  (void) window;
  if (!is_active (self))
    return;
  if (!self->account && g_list_model_get_n_items (mesh_account_list_model (self->services->accounts)) == 0)
    mesh_task_aborted (MESH_TASK (self));
  else if (self->account)
    {
      g_autoptr (MeshAuthSession) session = mesh_minecraft_account_session (self->account, self->online);
      if (mesh_auth_session_data (session)->status == MESH_AUTH_REQUIRES_PROFILE)
        mesh_task_aborted (MESH_TASK (self));
      else
        authenticate (self);
    }
  else
    authenticate (self);
}

static void
auth_answered (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (MeshLaunchController) self = data;
  const gchar *response = adw_alert_dialog_choose_finish (ADW_ALERT_DIALOG (source), result);
  if (!is_active (self))
    return;
  if (g_strcmp0 (response, "demo") == 0)
    start_demo (self);
  else if (g_strcmp0 (response, "accounts") == 0)
    {
      const gchar *kind = g_object_get_data (source, "mesh-auth-prompt");
      g_autoptr (GtkWindow) parent = parent_window (self);
      if (g_str_equal (kind, "expired"))
        {
          g_autoptr (GError) error = NULL;
          if (!mesh_account_list_remove (self->services->accounts, self->account, &error))
            {
              mesh_task_fail (MESH_TASK (self), error);
              return;
            }
          g_clear_object (&self->account);
        }
      GtkWindow *accounts = mesh_application_open_accounts (self->app, parent,
                                                            self->account ? mesh_minecraft_account_id (self->account) : NULL);
      g_signal_connect_object (accounts, "destroy", G_CALLBACK (accounts_closed), self, 0);
    }
  else
    mesh_task_aborted (MESH_TASK (self));
}

static void
auth_prompt (MeshLaunchController *self, const gchar *kind, const gchar *title, const gchar *body, const gchar *account_button, gboolean show_demo)
{
  AdwAlertDialog *dialog = mesh_custom_message_box_new (title, body, FALSE);
  g_object_set_data (G_OBJECT (dialog), "mesh-auth-prompt", (gpointer) kind);
  adw_alert_dialog_add_response (dialog, "cancel", _ ("Cancel"));
  if (account_button)
    adw_alert_dialog_add_response (dialog, "accounts", account_button);
  if (show_demo)
    adw_alert_dialog_add_response (dialog, "demo", C_ ("LaunchController|", "Play Demo"));
  adw_alert_dialog_set_default_response (dialog, account_button ? "accounts" : "cancel");
  adw_alert_dialog_set_close_response (dialog, "cancel");
  g_autoptr (GtkWindow) parent = parent_window (self);
  adw_alert_dialog_choose (dialog, GTK_WIDGET (parent), mesh_task_cancellable (MESH_TASK (self)), auth_answered, g_object_ref (self));
}

static void
profile_chosen (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) source;
  g_autoptr (MeshLaunchController) self = data;
  g_autoptr (GError) error = NULL;
  g_autoptr (MeshProfileSelection) selection = mesh_profile_select_dialog_finish (result, &error);
  if (!is_active (self))
    return;
  if (!selection || !selection->account)
    {
      if (error)
        mesh_task_fail (MESH_TASK (self), error);
      else
        mesh_task_aborted (MESH_TASK (self));
      return;
    }
  g_set_object (&self->account, selection->account);
  if (selection->as_global_default && !mesh_account_list_set_default (self->services->accounts, self->account, &error))
    {
      mesh_task_fail (MESH_TASK (self), error);
      return;
    }
  authenticate (self);
}

static void set_offline_name (MeshLaunchController *self);

static void
refresh_done (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) source;
  g_autoptr (MeshLaunchController) self = data;
  g_autoptr (GError) error = NULL;
  gboolean success = mesh_progress_dialog_run_finish (result, &error);
  if (!is_active (self))
    return;
  self->refreshed = TRUE;
  if (!success && g_error_matches (error, G_IO_ERROR, G_IO_ERROR_CANCELLED))
    self->online = FALSE;
  authenticate (self);
}

static void
wait_for_refresh (MeshMinecraftAccount *account, MeshLaunchController *self)
{
  if (mesh_minecraft_account_state (account) == MESH_ACCOUNT_WORKING)
    return;
  g_clear_signal_handler (&self->refresh_changed, account);
  self->refreshed = TRUE;
  if (is_active (self))
    authenticate (self);
}

static void
refresh_account (MeshLaunchController *self)
{
  if (mesh_minecraft_account_state (self->account) == MESH_ACCOUNT_WORKING)
    {
      self->refresh_changed = g_signal_connect_object (self->account, "changed", G_CALLBACK (wait_for_refresh), self, 0);
      return;
    }
  const MeshAccountOptions options = { .operation = MESH_ACCOUNT_REFRESH };
  g_autoptr (MeshTask) task = mesh_account_task_new (self->account, self->services->session, &options);
  g_autoptr (GtkWindow) parent = parent_window (self);
  mesh_progress_dialog_run_async (GTK_WIDGET (parent), task, self->online ? C_ ("LaunchController|", "Play Offline") : NULL,
                                  mesh_task_cancellable (MESH_TASK (self)), refresh_done, g_object_ref (self));
}

static void
offline_name_chosen (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) source;
  g_autoptr (MeshLaunchController) self = data;
  gboolean retry = FALSE;
  g_autofree gchar *name = mesh_offline_name_dialog_finish (result, &retry, NULL);
  if (!is_active (self))
    return;
  if (retry)
    {
      self->online = TRUE;
      self->refreshed = FALSE;
      authenticate (self);
    }
  else if (name)
    {
      write_setting (self->services->settings, "LastOfflinePlayerName", g_variant_new_string (name), NULL);
      g_set_str (&self->offline_name, name);
      set_offline_name (self);
    }
  else
    mesh_task_aborted (MESH_TASK (self));
}

static void
set_offline_name (MeshLaunchController *self)
{
  if (self->offline_name && *self->offline_name)
    {
      if (mesh_auth_session_make_offline (self->auth, self->offline_name))
        launch_game (self);
      else
        mesh_task_fail_message (MESH_TASK (self), C_ ("LaunchController|", "Invalid player name."));
      return;
    }
  g_autofree gchar *last = setting_string (self->services->settings, "LastOfflinePlayerName");
  g_autoptr (GtkWindow) parent = parent_window (self);
  mesh_offline_name_dialog_choose (GTK_WIDGET (parent), *last ? last : mesh_auth_session_data (self->auth)->player_name,
                                   mesh_task_cancellable (MESH_TASK (self)), offline_name_chosen, g_object_ref (self));
}

static void
authenticate (MeshLaunchController *self)
{
  if (self->demo)
    {
      start_demo (self);
      return;
    }
  if (!self->account)
    {
      MeshMinecraftAccount *account = mesh_account_list_default (self->services->accounts);
      if (account)
        self->account = g_object_ref (account);
      else if (g_list_model_get_n_items (mesh_account_list_model (self->services->accounts)) == 0)
        {
          auth_prompt (self, "empty", C_ ("LaunchController|", "No Accounts"),
                       C_ ("LaunchController|", "Add a Minecraft account to play the full game. You can try the demo on supported versions."),
                       C_ ("LaunchController|", "Add Account"), supports_demo (self));
          return;
        }
      else
        {
          g_autoptr (GtkWindow) parent = parent_window (self);
          mesh_profile_select_dialog_choose (GTK_WIDGET (parent), self->services->accounts,
                                             C_ ("LaunchController|", "Which account would you like to use?"), TRUE, FALSE, mesh_task_cancellable (MESH_TASK (self)),
                                             profile_chosen, g_object_ref (self));
          return;
        }
    }

  MeshAccountState state = mesh_minecraft_account_state (self->account);
  if (state == MESH_ACCOUNT_GONE)
    {
      mesh_task_fail_message (MESH_TASK (self), C_ ("LaunchController|", "The account no longer exists on the servers. It may have been migrated, in which case please add the new account you migrated this one to."));
      return;
    }
  if (state == MESH_ACCOUNT_EXPIRED)
    {
      auth_prompt (self, "expired", C_ ("LaunchController|", "Account refresh failed"),
                   C_ ("LaunchController|", "The account has expired and needs to be logged into manually. Press OK to open the accounts window."),
                   C_ ("LaunchController|", "Open Accounts"), FALSE);
      return;
    }
  if (!self->refreshed && (state == MESH_ACCOUNT_WORKING ||
                           (self->online && state != MESH_ACCOUNT_ONLINE &&
                            !mesh_minecraft_account_is_in_use (self->account))))
    {
      refresh_account (self);
      return;
    }
  g_clear_object (&self->auth);
  self->auth = mesh_minecraft_account_session (self->account, self->online && state == MESH_ACCOUNT_ONLINE);
  switch (mesh_auth_session_data (self->auth)->status)
    {
    case MESH_AUTH_PLAYABLE_ONLINE:
      launch_game (self);
      break;
    case MESH_AUTH_PLAYABLE_OFFLINE:
      set_offline_name (self);
      break;
    case MESH_AUTH_REQUIRES_PROFILE:
      auth_prompt (self, "profile", C_ ("LaunchController|", "Account doesn't have a Minecraft profile"),
                   C_ ("LaunchController|", "The account doesn't have a Minecraft profile yet.\nYou need to create a profile first to play.\n\nDo you want to open the Accounts dialog?"),
                   C_ ("LaunchController|", "Open Accounts"), FALSE);
      break;
    default:
      if (state == MESH_ACCOUNT_ONLINE)
        auth_prompt (self, "demo", C_ ("LaunchController|", "Play demo?"), supports_demo (self) ? C_ ("LaunchController|", "This account does not own Minecraft.\nYou need to purchase the game first to play it.\n\nDo you want to play the demo?") : C_ ("LaunchController|", "This account does not own Minecraft and this version does not support demo mode."),
                     NULL, supports_demo (self));
      else
        mesh_task_fail_message (MESH_TASK (self), C_ ("LaunchController|", "Account refresh failed"));
      break;
    }
}

static void
execute (MeshTask *task)
{
  MeshLaunchController *self = MESH_LAUNCH_CONTROLLER (task);
  g_autofree gchar *args = mesh_instance_setting_string (self->instance, "JvmArgs", "");
  g_autoptr (GtkWindow) parent = g_weak_ref_get (&self->parent);
  if (mesh_java_check_jvm_args (args, parent))
    authenticate (self);
  else
    mesh_task_fail_message (task, C_ ("LaunchController|", "Invalid Java arguments specified. Please fix this first."));
}

static gboolean
can_abort (MeshTask *task)
{
  MeshLaunchController *self = MESH_LAUNCH_CONTROLLER (task);
  return !self->launch || mesh_task_can_abort (MESH_TASK (self->launch));
}

static gboolean
abort_launch (MeshTask *task)
{
  MeshLaunchController *self = MESH_LAUNCH_CONTROLLER (task);
  if (self->launch)
    return mesh_task_abort (MESH_TASK (self->launch));
  mesh_task_aborted (task);
  g_cancellable_cancel (mesh_task_cancellable (task));
  return TRUE;
}

static void
kill_answered (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (MeshLaunchController) self = data;
  self->kill_prompt = FALSE;
  const gchar *response = adw_alert_dialog_choose_finish (ADW_ALERT_DIALOG (source), result);
  if (g_strcmp0 (response, "kill") == 0)
    mesh_task_abort (MESH_TASK (self));
}

void
mesh_launch_controller_kill (MeshTask *task)
{
  MeshLaunchController *self = MESH_LAUNCH_CONTROLLER (task);
  if (!mesh_task_can_abort (task) || self->kill_prompt)
    return;
  if (!self->launch)
    {
      mesh_task_abort (task);
      return;
    }
  self->kill_prompt = TRUE;
  AdwAlertDialog *dialog = mesh_custom_message_box_new (C_ ("LaunchController|", "Kill Minecraft?"),
                                                        C_ ("LaunchController|", "This can cause the instance to get corrupted and should only be used if Minecraft is frozen for some reason"), FALSE);
  adw_alert_dialog_add_responses (dialog, "cancel", _ ("Cancel"), "kill", C_ ("LaunchController|", "Kill"), NULL);
  adw_alert_dialog_set_response_appearance (dialog, "kill", ADW_RESPONSE_DESTRUCTIVE);
  adw_alert_dialog_set_default_response (dialog, "cancel");
  adw_alert_dialog_set_close_response (dialog, "cancel");
  g_autoptr (GtkWindow) parent = parent_window (self);
  adw_alert_dialog_choose (dialog, GTK_WIDGET (parent), mesh_task_cancellable (task), kill_answered, g_object_ref (self));
}

static void
finalize (GObject *object)
{
  MeshLaunchController *self = MESH_LAUNCH_CONTROLLER (object);
  g_weak_ref_clear (&self->parent);
  g_clear_object (&self->instance);
  g_clear_object (&self->account);
  g_clear_object (&self->auth);
  g_clear_object (&self->launch);
  g_clear_object (&self->target);
  g_clear_object (&self->profiler);
  g_free (self->offline_name);
  G_OBJECT_CLASS (mesh_launch_controller_parent_class)->finalize (object);
}

static void
mesh_launch_controller_class_init (MeshLaunchControllerClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = finalize;
  MESH_TASK_CLASS (klass)->execute = execute;
  MESH_TASK_CLASS (klass)->can_abort = can_abort;
  MESH_TASK_CLASS (klass)->abort = abort_launch;
}

static void
mesh_launch_controller_init (MeshLaunchController *self)
{
  g_weak_ref_init (&self->parent, NULL);
}

MeshTask *
mesh_launch_controller_new (MeshApplication *app, const MeshServices *services, MeshInstance *instance, GtkWindow *parent, gboolean online, gboolean demo, MeshMinecraftAccount *account, const gchar *offline_name, MeshQuickPlayTarget *target, MeshProfiler *profiler)
{
  MeshLaunchController *self = g_object_new (MESH_TYPE_LAUNCH_CONTROLLER, NULL);
  self->app = app;
  self->services = services;
  self->instance = g_object_ref (instance);
  self->online = online;
  self->demo = demo;
  self->offline_name = g_strdup (offline_name);
  if (account)
    self->account = g_object_ref (account);
  if (target)
    self->target = g_object_ref (target);
  if (profiler)
    self->profiler = g_object_ref (profiler);
  g_weak_ref_set (&self->parent, parent);
  return MESH_TASK (self);
}
