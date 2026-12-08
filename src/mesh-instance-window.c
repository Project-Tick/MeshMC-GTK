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

#include "mesh-desktop-integration.h"
#include "mesh-pages.h"
#include "mesh-windows.h"

typedef struct
{
  MeshApplication *app;
  const MeshServices *services;
  MeshInstance *instance;
  GtkWindow *window;
  GtkWidget *pages, *settings_page, *launch, *offline;
  AdwButtonContent *launch_content, *offline_content;
} InstanceWindow;

static void
view_free (gpointer data)
{
  InstanceWindow *view = data;
  g_object_unref (view->instance);
  g_free (view);
}

static gboolean
close_requested (GtkWindow *window, InstanceWindow *view)
{
  gboolean gone = mesh_instance_status (view->instance) == MESH_INSTANCE_GONE;
  if (!gone && mesh_gui_close_visible_dialog (window))
    return TRUE;
  g_autoptr (GError) error = NULL;
  if (!gone && !mesh_page_container_prepare_close (view->pages, &error))
    {
      if (error)
        mesh_custom_message_box_show (GTK_WIDGET (window), _ ("Error"), error->message);
      return TRUE;
    }
  mesh_gui_save_window_geometry (window, view->services->settings, "ConsoleWindowGeometry", NULL);
  return FALSE;
}

static void
change_title_and_buttons (InstanceWindow *view)
{
  g_autofree gchar *name = mesh_instance_name (view->instance);
  gtk_window_set_title (view->window, name);
  gboolean running = mesh_instance_is_running (view->instance);
  gboolean launchable = mesh_instance_can_launch (view->instance);
  const gchar *label = running ? _ ("Stop") : C_ ("InstanceWindow|", "Launch");
  gboolean compact = adw_application_window_get_current_breakpoint (ADW_APPLICATION_WINDOW (view->window)) != NULL;
  adw_button_content_set_label (view->launch_content, compact ? "" : label);
  adw_button_content_set_label (view->offline_content, compact ? "" : C_ ("InstanceWindow|", "Launch Offline"));
  adw_button_content_set_icon_name (view->launch_content, running ? "media-playback-stop-symbolic" : "media-playback-start-symbolic");
  gtk_accessible_update_property (GTK_ACCESSIBLE (view->launch), GTK_ACCESSIBLE_PROPERTY_LABEL, label, -1);
  gtk_widget_set_tooltip_text (view->launch, label);
  gtk_widget_set_sensitive (view->launch, running || launchable);
  gtk_widget_set_visible (view->offline, !running);
  gtk_widget_set_sensitive (view->offline, launchable);
  gtk_widget_remove_css_class (view->launch, running ? "suggested-action" : "destructive-action");
  gtk_widget_add_css_class (view->launch, running ? "destructive-action" : "suggested-action");
}

static void
breakpoint_changed (AdwApplicationWindow *window, GParamSpec *property, InstanceWindow *view)
{
  (void) window;
  (void) property;
  change_title_and_buttons (view);
}

static void
properties_changed (MeshInstance *instance, GtkWindow *window)
{
  (void) instance;
  InstanceWindow *view = g_object_get_data (G_OBJECT (window), "mesh-instance-window");
  change_title_and_buttons (view);
  mesh_page_container_refresh (view->pages);
}

static void
running_changed (MeshInstance *instance, gboolean running, GtkWindow *window)
{
  properties_changed (instance, window);
  if (running)
    mesh_instance_window_select (window, "console");
}

static void
status_changed (MeshInstance *instance, gint previous, gint status, GtkWindow *window)
{
  (void) instance;
  (void) previous;
  if (status == MESH_INSTANCE_GONE)
    gtk_window_close (window);
}

static void
launch (MeshInstance *instance, gboolean online, MeshQuickPlayTarget *quick_play, gpointer data)
{
  InstanceWindow *view = data;
  mesh_application_launch (view->app, instance, view->window, online, FALSE, NULL, NULL, quick_play);
}

static void
launch_clicked (GtkButton *button, InstanceWindow *view)
{
  if (mesh_instance_is_running (view->instance))
    mesh_application_kill (view->app, view->instance);
  else
    launch (view->instance, GTK_WIDGET (button) == view->launch, NULL, view);
}

static void
help_action (GSimpleAction *action, GVariant *parameter, gpointer data)
{
  (void) action;
  (void) parameter;
  InstanceWindow *view = data;
  g_autoptr (GError) error = NULL;
  if (!mesh_page_container_help (view->pages, &error) && error)
    mesh_custom_message_box_show (GTK_WIDGET (view->window), _ ("Error"), error->message);
}

static void
close_action (GSimpleAction *action, GVariant *parameter, gpointer data)
{
  (void) action;
  (void) parameter;
  InstanceWindow *view = data;
  gtk_window_close (view->window);
}

static void
navigate (GtkWidget *page, const gchar *id, gpointer data)
{
  (void) page;
  GtkWidget *pages = ((InstanceWindow *) data)->pages;
  if (id)
    mesh_page_container_select (pages, id);
  else
    mesh_page_container_refresh (pages);
}

static void
refresh (GtkWidget *page, gpointer data)
{
  (void) page;
  mesh_page_container_refresh (((InstanceWindow *) data)->pages);
}

static void
show_global (GtkWindow *parent, const gchar *id, gpointer data)
{
  mesh_application_show_settings (((InstanceWindow *) data)->app, parent, id);
}

static void
legacy_upgraded (GtkWidget *page, gpointer data)
{
  (void) page;
  gtk_window_close (((InstanceWindow *) data)->window);
}

static gboolean
log_filter (const gchar *relative, gpointer data)
{
  return mesh_instance_matches_log_path (data, relative);
}

static void
add (InstanceWindow *view, MeshPageSpec page)
{
  const struct
  {
    const gchar *page, *icon;
  } icons[] = {
    { "console", "log" },
    { "version", "minecraft" },
    { "mods", "loadermods" },
    { "coremods", "coremods" },
    { "resourcepacks", "resourcepacks" },
    { "texturepacks", "resourcepacks" },
    { "shaderpacks", "shaderpacks" },
    { "datapacks", "datapacks" },
    { "notes", "notes" },
    { "worlds", "worlds" },
    { "servers", "unknown_server" },
    { "screenshots", "screenshots" },
    { "settings", "instance-settings" },
    { "logs", "log" },
    { "upgrade", "refresh" },
  };
  for (guint i = 0; i < G_N_ELEMENTS (icons); ++i)
    if (g_str_equal (page.id, icons[i].page))
      {
        page.icon_name = icons[i].icon;
        break;
      }
  if (g_str_equal (page.id, "managed-pack"))
    {
      g_autofree gchar *provider = mesh_instance_pack_field (view->instance, "PackProvider");
      page.icon_name = g_str_equal (provider, "curseforge") ? "flame" : "modrinth";
    }
  mesh_page_container_add (view->pages, &page);
}

static void
add_pages (InstanceWindow *view)
{
  const MeshServices *s = view->services;
  MeshInstance *instance = view->instance;
  MeshPageSpec log = mesh_log_page_new (instance, s->settings, s->session, refresh, view);
  add (view, log);

  MeshWorldList *worlds = NULL;
  if (MESH_IS_MINECRAFT_INSTANCE (instance))
    {
      MeshMinecraftInstance *minecraft = MESH_MINECRAFT_INSTANCE (instance);
      add (view, mesh_version_page_new (minecraft, s->settings, s->metadata, s->accounts, s->themes, navigate, view));
      add (view, mesh_managed_pack_page_new (instance, s->instances, s->session, s->cache, refresh, view));
      const struct
      {
        MeshMinecraftPath path;
        const gchar *id, *title, *help;
        MeshContentType type;
      } mods[] = {
        { MESH_MINECRAFT_MODS, "mods", "Loader mods", "Loader-mods", MESH_CONTENT_MOD },
        { MESH_MINECRAFT_CORE_MODS, "coremods", "Core mods", "Core-mods", MESH_CONTENT_MOD },
        { MESH_MINECRAFT_RESOURCE_PACKS, "resourcepacks", "Resource Packs", "Resource-packs", MESH_CONTENT_RESOURCE_PACK },
        { MESH_MINECRAFT_TEXTURE_PACKS, "texturepacks", "Texture Packs", "Texture-packs", MESH_CONTENT_RESOURCE_PACK },
        { MESH_MINECRAFT_SHADER_PACKS, "shaderpacks", "Shader Packs", "Shader-packs", MESH_CONTENT_SHADER_PACK },
      };
      for (guint i = 0; i < G_N_ELEMENTS (mods); ++i)
        {
          MeshModFolder *folder = mesh_minecraft_instance_mods (minecraft, mods[i].path);
          if (folder)
            add (view, mesh_mod_folder_page_new (instance, folder, s->settings, mods[i].id,
                                                 g_dpgettext2 (GETTEXT_PACKAGE, "InstancePageProvider|", mods[i].title), mods[i].help, mods[i].type, s->metadata, s->session, s->cache));
        }
      add (view, mesh_global_data_pack_page_new (minecraft, s->settings, s->metadata, s->session, s->cache, refresh, view));
      worlds = mesh_minecraft_instance_worlds (minecraft, NULL);
    }
  else if (MESH_IS_LEGACY_INSTANCE (instance))
    {
      MeshLegacyInstance *legacy = MESH_LEGACY_INSTANCE (instance);
      add (view, mesh_legacy_upgrade_page_new (legacy, s->instances, legacy_upgraded, view));
      worlds = mesh_legacy_instance_worlds (legacy, NULL);
    }

  add (view, mesh_notes_page_new (instance));
  if (worlds)
    add (view, mesh_world_list_page_new (instance, worlds, s->settings, s->metadata, s->session, s->cache, launch, view));
  if (MESH_IS_MINECRAFT_INSTANCE (instance))
    add (view, mesh_servers_page_new (instance, launch, view));
  const gchar *game = mesh_instance_path (instance, MESH_INSTANCE_GAME_ROOT);
  if (game)
    {
      g_autofree gchar *screenshots = g_build_filename (game, "screenshots", NULL);
      add (view, mesh_screenshots_page_new (screenshots, s->session));
    }
  if (MESH_IS_MINECRAFT_INSTANCE (instance))
    {
      MeshPageSpec settings = mesh_instance_settings_page_new (instance, s->settings, s->runtimes, s->checker_jar,
                                                               s->binary_directory, s->ram, show_global, view);
      view->settings_page = settings.content;
      add (view, settings);
    }
  const gchar *logs = mesh_instance_path (instance, MESH_INSTANCE_LOG_ROOT);
  if (logs)
    add (view, mesh_other_logs_page_new (logs, log_filter, g_object_ref (instance), g_object_unref, s->settings, s->session));
}

GtkWindow *
mesh_instance_window_new (MeshApplication *app, const MeshServices *services, MeshInstance *instance)
{
  GtkWindow *window = GTK_WINDOW (adw_application_window_new (services->gtk));
  g_autoptr (GtkWindowGroup) group = gtk_window_group_new ();
  gtk_window_group_add_window (group, window);
  gtk_widget_add_css_class (GTK_WIDGET (window), "mesh-instance-window");
  gtk_application_window_set_show_menubar (GTK_APPLICATION_WINDOW (window), FALSE);
  gtk_window_set_default_size (window, 850, 580);
  gtk_window_set_icon_name (window, mesh_desktop_application_id ());
  mesh_gui_restore_window_geometry (window, services->settings, "ConsoleWindowGeometry");
  InstanceWindow *view = g_new0 (InstanceWindow, 1);
  view->window = window;
  view->app = app;
  view->services = services;
  view->instance = g_object_ref (instance);
  g_object_set_data_full (G_OBJECT (window), "mesh-instance-window", view, view_free);

  g_autofree gchar *title = mesh_instance_name (instance);
  AdwHeaderBar *header;
  view->pages = mesh_page_container_new_navigation (window, title, &header);
  mesh_gui_set_window_theme (window, services->themes);
  mesh_page_container_set_theme (view->pages, services->themes);
  add_pages (view);
  adw_application_window_set_content (ADW_APPLICATION_WINDOW (window), view->pages);

  const GActionEntry actions[] = {
    { .name = "help", .activate = help_action },
    { .name = "close", .activate = close_action },
  };
  g_action_map_add_action_entries (G_ACTION_MAP (window), actions, G_N_ELEMENTS (actions), view);
  GtkWidget *help = gtk_button_new_from_icon_name ("help-browser-symbolic");
  gtk_actionable_set_action_name (GTK_ACTIONABLE (help), "win.help");
  gtk_widget_set_tooltip_text (help, _ ("Help"));
  gtk_accessible_update_property (GTK_ACCESSIBLE (help), GTK_ACCESSIBLE_PROPERTY_LABEL, _ ("Help"), -1);
  adw_header_bar_pack_end (header, help);
  view->launch = gtk_button_new ();
  view->launch_content = ADW_BUTTON_CONTENT (adw_button_content_new ());
  gtk_widget_set_name (GTK_WIDGET (view->launch_content), "instance-window-launch");
  adw_button_content_set_can_shrink (view->launch_content, TRUE);
  gtk_button_set_child (GTK_BUTTON (view->launch), GTK_WIDGET (view->launch_content));
  adw_header_bar_pack_end (header, view->launch);
  view->offline = gtk_button_new ();
  view->offline_content = ADW_BUTTON_CONTENT (adw_button_content_new ());
  gtk_widget_set_name (GTK_WIDGET (view->offline_content), "instance-window-launch-offline");
  const gchar *offline_label = C_ ("InstanceWindow|", "Launch Offline");
  adw_button_content_set_icon_name (view->offline_content, "network-offline-symbolic");
  adw_button_content_set_can_shrink (view->offline_content, TRUE);
  gtk_button_set_child (GTK_BUTTON (view->offline), GTK_WIDGET (view->offline_content));
  gtk_widget_set_tooltip_text (view->offline, offline_label);
  gtk_accessible_update_property (GTK_ACCESSIBLE (view->offline), GTK_ACCESSIBLE_PROPERTY_LABEL, offline_label, -1);
  adw_header_bar_pack_end (header, view->offline);

  g_signal_connect (window, "close-request", G_CALLBACK (close_requested), view);
  g_signal_connect (window, "notify::current-breakpoint", G_CALLBACK (breakpoint_changed), view);
  g_signal_connect (view->launch, "clicked", G_CALLBACK (launch_clicked), view);
  g_signal_connect (view->offline, "clicked", G_CALLBACK (launch_clicked), view);
  g_signal_connect_object (instance, "running-status-changed", G_CALLBACK (running_changed), window, 0);
  g_signal_connect_object (instance, "properties-changed", G_CALLBACK (properties_changed), window, 0);
  g_signal_connect_object (instance, "status-changed", G_CALLBACK (status_changed), window, 0);
  change_title_and_buttons (view);
  return window;
}

gboolean
mesh_instance_window_select (GtkWindow *window, const gchar *page)
{
  InstanceWindow *view = g_object_get_data (G_OBJECT (window), "mesh-instance-window");
  return mesh_page_container_select (view->pages, page);
}

gboolean
mesh_instance_window_save (GtkWindow *window, GError **error)
{
  InstanceWindow *view = g_object_get_data (G_OBJECT (window), "mesh-instance-window");
  return mesh_page_container_save (view->pages, error);
}

void
mesh_instance_window_reload_settings (GtkWindow *window)
{
  InstanceWindow *view = g_object_get_data (G_OBJECT (window), "mesh-instance-window");
  if (view && view->settings_page)
    mesh_instance_settings_page_reload (view->settings_page);
}
