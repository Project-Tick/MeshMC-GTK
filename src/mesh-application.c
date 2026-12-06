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

#include <errno.h>
#include <glib/gstdio.h>
#include <stdio.h>

#ifdef __APPLE__
#include <mach-o/dyld.h>
#include <sys/sysctl.h>
#elif defined(G_OS_UNIX)
#include <unistd.h>
#endif
#ifdef G_OS_WIN32
#include <windows.h>
#endif

#include "mesh-config.h"
#include "mesh-base-external-tool.h"
#include "mesh-commandline.h"
#include "mesh-desktop-integration.h"
#include "mesh-desktop-services.h"
#include "mesh-index.h"
#include "mesh-ini-file.h"
#include "mesh-java-utils.h"
#include "mesh-launcher-runtime.h"
#include "mesh-pages.h"
#include "mesh-quick-play-target.h"
#include "mesh-settings-page.h"
#include "mesh-wizard.h"

struct _MeshApplication
{
  MeshServices services;
  GtkWindow *main, *wizard;
  GHashTable *windows, *controllers;
  GQueue pending;
  GCancellable *cancel;
  gchar *directory, *program, *binary, *resources, *checker_jar, *root;
  FILE *log;
  gboolean initialized, restart;
  gint status;
};

typedef struct
{
  gchar *instance, *profile, *name, *server, *world, *import;
  gboolean offline;
} StartupRequest;

static const MeshCommandOption options[] = {
  { "help", MESH_OPTION_SWITCH, 'h', FALSE, NULL, "Display this help and exit.", NULL },
  { "version", MESH_OPTION_SWITCH, 'V', FALSE, NULL, "Display program version and exit.", NULL },
  { "dir", MESH_OPTION_VALUE, 'd', FALSE, "directory", "Use the supplied folder as application root (use '.' for current).", NULL },
  { "launch", MESH_OPTION_VALUE, 'l', FALSE, "instance", "Launch the specified instance (by instance ID).", NULL },
  { "server", MESH_OPTION_VALUE, 's', FALSE, "address", "Join the specified server on launch.", NULL },
  { "world", MESH_OPTION_VALUE, 'w', FALSE, "world", "Join the singleplayer world with the specified folder name on launch.", NULL },
  { "profile", MESH_OPTION_VALUE, 'a', FALSE, "profile", "Use the account specified by its profile name.", NULL },
  { "offline", MESH_OPTION_SWITCH, 'o', FALSE, NULL, "Launch offline.", NULL },
  { "name", MESH_OPTION_VALUE, 'n', FALSE, "name", "When launching offline, use the specified name.", NULL },
  { "import", MESH_OPTION_VALUE, 'I', FALSE, "archive", "Import instance from specified zip (local path or URL).", NULL },
  { "archive", MESH_OPTION_POSITIONAL, 0, FALSE, "archive", "Instance archive to import.", NULL },
};

static const MeshCommand command = { options, G_N_ELEMENTS (options), MESH_FLAGS_GNU, MESH_ARGUMENT_SPACE_OR_EQUALS };

static void
startup_request_free (StartupRequest *request)
{
  g_free (request->instance);
  g_free (request->profile);
  g_free (request->name);
  g_free (request->server);
  g_free (request->world);
  g_free (request->import);
  g_free (request);
}

static const gchar *
argument (GHashTable *args, const gchar *key)
{
  GVariant *value = g_hash_table_lookup (args, key);
  return value && g_variant_is_of_type (value, G_VARIANT_TYPE_STRING) ? g_variant_get_string (value, NULL) : NULL;
}

static gboolean
flag (GHashTable *args, const gchar *key)
{
  GVariant *value = g_hash_table_lookup (args, key);
  return value && g_variant_is_of_type (value, G_VARIANT_TYPE_BOOLEAN) && g_variant_get_boolean (value);
}

static gchar *
canonical_filename (const gchar *value, const gchar *cwd)
{
  g_autofree gchar *scheme = value ? g_uri_parse_scheme (value) : NULL;
  return !value ? NULL : scheme && !g_path_is_absolute (value) ? g_strdup (value)
                                                               : g_canonicalize_filename (value, cwd);
}

static gboolean
valid_request (GHashTable *args, GError **error)
{
  const gchar *problem = NULL;
  if (argument (args, "server") && argument (args, "world"))
    problem = "--server and --world are mutually exclusive!";
  else if (!argument (args, "launch") && (argument (args, "server") || argument (args, "world") ||
                                          argument (args, "profile") || flag (args, "offline")))
    problem = "--server, --world, --profile and --offline require --launch.";
  else if (argument (args, "name") && !flag (args, "offline"))
    problem = "--name requires --launch and --offline.";
  else if (argument (args, "import") && argument (args, "archive"))
    problem = "Specify one archive to import.";
  if (problem)
    g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT, problem);
  return !problem;
}

static void
register_settings (MeshSettings *settings)
{
  const struct
  {
    const gchar *key, *alias, *value;
  } strings[] = {
    { "ShownNotifications", NULL, "" },
    { "LastUsedGroupForNewInstance", NULL, "" },
    { "ConsoleFont", NULL, "Monospace" },
    { "InstanceDir", NULL, "instances" },
    { "AdditionalInstanceDirs", NULL, "" },
    { "LastUsedInstDirForNewInstance", NULL, "" },
    { "CentralModsDir", "ModsDir", "mods" },
    { "IconsDir", NULL, "icons" },
    { "DefaultInstanceIcon", NULL, "" },
    { "SkinsDir", NULL, "skins" },
    { "JsonEditor", NULL, "" },
    { "ProxyType", NULL, "None" },
    { "ProxyAddr", "ProxyHostName", "127.0.0.1" },
    { "ProxyUser", "ProxyUsername", "" },
    { "ProxyPass", "ProxyPassword", "" },
    { "JavaPath", NULL, "" },
    { "JavaDir", NULL, "java" },
    { "JavaArchitecture", NULL, "" },
    { "JavaVersion", NULL, "" },
    { "JavaVendor", NULL, "" },
    { "LastHostname", NULL, "" },
    { "JvmArgs", NULL, "" },
    { "MCLaunchMethod", NULL, "LauncherPart" },
    { "LastOfflinePlayerName", NULL, "" },
    { "WrapperCommand", NULL, "" },
    { "PreLaunchCommand", "PreLaunchCmd", "" },
    { "PostExitCommand", "PostExitCmd", "" },
    { "InstSortMode", NULL, "Name" },
    { "SelectedInstance", NULL, "" },
    { "MainWindowState", NULL, "" },
    { "MainWindowGeometry", NULL, "" },
    { "ConsoleWindowState", NULL, "" },
    { "ConsoleWindowGeometry", NULL, "" },
    { "SettingsGeometry", NULL, "" },
    { "PagedGeometry", NULL, "" },
    { "DataPackManagerGeometry", NULL, "" },
    { "NewInstanceGeometry", NULL, "" },
    { "AccountsDialogGeometry", NULL, "" },
    { "AccountsDialogSplitterState", NULL, "" },
    { "PasteEEAPIKey", NULL, "meshmc" },
  };
  const struct
  {
    const gchar *key, *alias;
    gboolean value;
  } booleans[] = {
    { "MacNativeMenuBar", "UseMacNativeMenuBar", TRUE },
    { "ConfirmLogClear", NULL, TRUE },
    { "ApplicationsMenuEntry", NULL, TRUE },
    { "ConsoleOverflowStop", NULL, TRUE },
    { "ShowConsole", NULL, FALSE },
    { "AutoCloseConsole", NULL, FALSE },
    { "ShowConsoleOnError", NULL, TRUE },
    { "LogPrePostOutput", NULL, TRUE },
    { "LaunchMaximized", "MCWindowMaximize", FALSE },
    { "UseNativeOpenAL", NULL, FALSE },
    { "UseNativeGLFW", NULL, FALSE },
    { "ShowGameTime", NULL, TRUE },
    { "ShowGlobalGameTime", NULL, TRUE },
    { "RecordGameTime", NULL, TRUE },
    { "ShowGameTimeHours", NULL, FALSE },
  };
  const struct
  {
    const gchar *key, *alias;
    gint value;
  } integers[] = {
    { "ConsoleFontSize", NULL, 11 },
    { "ConsoleMaxLines", NULL, 100000 },
    { "MinecraftWinWidth", "MCWindowWidth", 854 },
    { "MinecraftWinHeight", "MCWindowHeight", 480 },
    { "ProxyPort", NULL, 8080 },
    { "MinMemAlloc", "MinMemoryAlloc", 512 },
    { "MaxMemAlloc", "MaxMemoryAlloc", 1024 },
    { "PermGen", NULL, 128 },
    { "InstanceIconSize", NULL, 48 },
  };
  for (guint i = 0; i < G_N_ELEMENTS (strings); ++i)
    mesh_settings_register (settings, (const gchar *[]){ strings[i].key, strings[i].alias, NULL }, g_variant_new_string (strings[i].value));
  for (guint i = 0; i < G_N_ELEMENTS (booleans); ++i)
    mesh_settings_register (settings, (const gchar *[]){ booleans[i].key, booleans[i].alias, NULL }, g_variant_new_boolean (booleans[i].value));
  for (guint i = 0; i < G_N_ELEMENTS (integers); ++i)
    mesh_settings_register (settings, (const gchar *[]){ integers[i].key, integers[i].alias, NULL }, g_variant_new_int32 (integers[i].value));
  mesh_settings_register_key (settings, "JavaTimestamp", g_variant_new_int64 (0));
  mesh_external_tools_register_settings (settings);
}

static gboolean
load_settings (MeshApplication *app, GError **error)
{
  g_autofree gchar *path = g_build_filename (app->directory, mesh_build_config.launcher_config_file, NULL);
  g_autoptr (GError) read_error = NULL;
  g_autoptr (GHashTable) values = mesh_ini_read (path, &read_error);
  if (!values && !g_error_matches (read_error, G_FILE_ERROR, G_FILE_ERROR_NOENT) &&
      !g_error_matches (read_error, G_IO_ERROR, G_IO_ERROR_NOT_FOUND))
    {
      g_propagate_error (error, g_steal_pointer (&read_error));
      return FALSE;
    }
  app->services.settings = mesh_settings_new ();
  if (!values)
    values = mesh_ini_new ();
  mesh_settings_attach_ini (app->services.settings, path, values);
  register_settings (app->services.settings);
  return TRUE;
}

static void
apply_proxy (MeshSettings *settings, gpointer data)
{
  MeshApplication *app = data;
  g_autofree gchar *mode = setting_string (settings, "ProxyType");
  if (g_str_equal (mode, "Default"))
    {
      soup_session_set_proxy_resolver (app->services.session, g_proxy_resolver_get_default ());
      return;
    }
  g_autofree gchar *uri = NULL;
  if (g_str_equal (mode, "HTTP") || g_str_equal (mode, "SOCKS5"))
    {
      g_autofree gchar *host = setting_string (settings, "ProxyAddr");
      g_autofree gchar *user = setting_string (settings, "ProxyUser");
      g_autofree gchar *password = setting_string (settings, "ProxyPass");
      guint port = CLAMP (setting_integer (settings, "ProxyPort"), 1, 65535);
      uri = g_uri_join_with_user (G_URI_FLAGS_NONE, g_str_equal (mode, "HTTP") ? "http" : "socks5",
                                  *user ? user : NULL, *user && *password ? password : NULL, NULL, host, port, "", NULL, NULL);
    }
  g_autoptr (GProxyResolver) resolver = g_simple_proxy_resolver_new (uri, NULL);
  soup_session_set_proxy_resolver (app->services.session, resolver);
}

static void
add_cache_bases (MeshApplication *app)
{
  static const struct
  {
    const gchar *key, *path;
  } bases[] = {
    { "asset_indexes", "assets/indexes" },
    { "asset_objects", "assets/objects" },
    { "versions", "versions" },
    { "libraries", "libraries" },
    { "minecraftforge", "mods/minecraftforge" },
    { "fmllibs", "mods/minecraftforge/libs" },
    { "liteloader", "mods/liteloader" },
    { "general", "cache" },
    { "ATLauncherPacks", "cache/ATLauncherPacks" },
    { "FTBPacks", "cache/FTBPacks" },
    { "TechnicPacks", "cache/TechnicPacks" },
    { "FlamePacks", "cache/FlamePacks" },
    { "FlameModIcons", "cache/FlameModIcons" },
    { "ModrinthPacks", "cache/ModrinthPacks" },
    { "ModrinthModIcons", "cache/ModrinthModIcons" },
    { "ContentImages", "cache/ContentImages" },
    { "root", "." },
    { "icons", "cache/icons" },
    { "meta", "meta" },
  };
  for (guint i = 0; i < G_N_ELEMENTS (bases); ++i)
    {
      g_autofree gchar *directory = g_build_filename (app->directory, bases[i].path, NULL);
      mesh_http_cache_add_base (app->services.cache, bases[i].key, directory);
    }
}

static void
log_message (const gchar *domain, GLogLevelFlags level, const gchar *message, gpointer data)
{
  MeshApplication *app = data;
  if (app->log)
    {
      g_autoptr (GDateTime) now = g_date_time_new_now_local ();
      g_autofree gchar *time = g_date_time_format (now, "%H:%M:%S");
      fprintf (app->log, "[%s] %s%s%s\n", time, domain ? domain : "", domain ? ": " : "", message);
      fflush (app->log);
    }
  g_log_default_handler (domain, level, message, NULL);
}

static gboolean
open_log (MeshApplication *app, GError **error)
{
  for (gint i = 4; i > 0; --i)
    {
      g_autofree gchar *from = g_strdup_printf ("%s-%d.log", mesh_build_config.launcher_name, i - 1);
      g_autofree gchar *to = g_strdup_printf ("%s-%d.log", mesh_build_config.launcher_name, i);
      if (g_file_test (from, G_FILE_TEST_IS_REGULAR) && !g_file_test (from, G_FILE_TEST_IS_SYMLINK))
        g_rename (from, to);
    }
  g_autofree gchar *path = g_strdup_printf ("%s-0.log", mesh_build_config.launcher_name);
  g_autoptr (GFile) file = g_file_new_for_path (path);
  if (g_file_test (path, G_FILE_TEST_IS_SYMLINK) && !g_file_delete (file, NULL, error))
    return FALSE;
  app->log = g_fopen (path, "w");
  if (!app->log)
    {
      g_set_error (error, G_FILE_ERROR, g_file_error_from_errno (errno), "%s: %s", path, g_strerror (errno));
      return FALSE;
    }
  g_log_set_default_handler (log_message, app);
  g_autofree gchar *version = mesh_build_config_printable_version ();
  g_message ("%s %s (%s)", mesh_build_config.launcher_name, version, mesh_build_config.git_commit);
  g_message ("GTK %u.%u.%u, data directory %s", gtk_get_major_version (), gtk_get_minor_version (), gtk_get_micro_version (), app->directory);
  return TRUE;
}

static gint
system_ram (void)
{
#if defined(__APPLE__)
  guint64 bytes = 0;
  size_t length = sizeof bytes;
  if (sysctlbyname ("hw.memsize", &bytes, &length, NULL, 0) == 0)
    return MIN (bytes / (1024 * 1024), G_MAXINT);
#elif defined(G_OS_WIN32)
  MEMORYSTATUSEX state = { .dwLength = sizeof state };
  if (GlobalMemoryStatusEx (&state))
    return MIN (state.ullTotalPhys / (1024 * 1024), G_MAXINT);
#elif defined(_SC_PHYS_PAGES)
  glong pages = sysconf (_SC_PHYS_PAGES), size = sysconf (_SC_PAGESIZE);
  if (pages > 0 && size > 0)
    return MIN ((guint64) pages * size / (1024 * 1024), G_MAXINT);
#endif
  return 0;
}

static void
icon_renamed (MeshIconList *icons, const gchar *old, const gchar *replacement, gpointer data)
{
  (void) icons;
  MeshApplication *app = data;
  GListModel *model = mesh_instance_list_model (app->services.instances);
  for (guint i = 0; i < g_list_model_get_n_items (model); ++i)
    {
      g_autoptr (MeshInstance) instance = g_list_model_get_item (model, i);
      g_autofree gchar *key = mesh_instance_icon (instance);
      if (g_strcmp0 (key, old) == 0)
        {
          g_autoptr (GVariant) value = g_variant_ref_sink (g_variant_new_string (replacement));
          mesh_instance_set_setting (instance, "iconKey", value, NULL);
        }
    }
  g_autofree gchar *default_key = setting_string (app->services.settings, "DefaultInstanceIcon");
  if (g_strcmp0 (old, default_key) == 0)
    write_setting (app->services.settings, "DefaultInstanceIcon", g_variant_new_string (replacement), NULL);
}

static gboolean
initialize (MeshApplication *app, GError **error)
{
  MeshServices *s = &app->services;
  if (!mesh_fs_ensure_directory (app->directory, error))
    return FALSE;
  if (g_chdir (app->directory) != 0)
    {
      g_set_error (error, G_FILE_ERROR, g_file_error_from_errno (errno), "%s: %s", app->directory, g_strerror (errno));
      return FALSE;
    }
  if (!open_log (app, error) || !load_settings (app, error))
    return FALSE;

  s->data_directory = app->directory;
  s->program = app->program;
  s->binary_directory = app->binary;
  s->resources = app->resources;
  s->checker_jar = app->checker_jar;
  s->ram = system_ram ();
  s->session = soup_session_new_with_options ("user-agent", mesh_build_config.user_agent, NULL);
  g_autofree gchar *certificates = g_build_filename (app->resources, "ca-bundle.pem", NULL);
  if (g_file_test (certificates, G_FILE_TEST_IS_REGULAR))
    {
      g_autoptr (GTlsDatabase) trust = g_tls_file_database_new (certificates, error);
      if (!trust)
        return FALSE;
      g_object_set (s->session, "tls-database", trust, NULL);
    }
  apply_proxy (s->settings, app);
  s->cache = mesh_http_cache_new_for_data_dir (app->directory);
  add_cache_bases (app);
  g_autoptr (GError) cache_error = NULL;
  if (!mesh_http_cache_load (s->cache, &cache_error) && cache_error)
    g_message ("HTTP cache: %s", cache_error->message);
  g_autofree gchar *meta = g_build_filename (app->directory, "meta", NULL);
  g_autoptr (MeshMirrors) mirrors = mesh_mirrors_new ();
  g_autoptr (MeshMetaSource) source = mesh_meta_source_new (meta, s->session, s->cache, mirrors, mesh_build_config.meta_mirrors);
  s->metadata = mesh_meta_index_new (source);

  gboolean in_build = g_str_equal (app->resources, MESH_BUILD_RESOURCES);
  GdkDisplay *display = gdk_display_get_default ();
  mesh_gui_configure_text_focus (display);
  s->themes = mesh_theme_manager_new (display);
  GtkIconTheme *icons = display ? gtk_icon_theme_get_for_display (display) : NULL;
  if (icons && !in_build)
    {
      g_autofree gchar *app_icons = g_build_filename (app->resources, "..", "icons", NULL);
      gtk_icon_theme_add_search_path (icons, app_icons);
    }
  s->icons = mesh_icon_list_new (NULL, "icons", NULL, icons, s->settings, error);
  if (!s->icons)
    return FALSE;
  if (icons)
    gtk_icon_theme_add_resource_path (icons, "/org/projecttick/MeshMC/icons");
  g_autofree gchar *skins = setting_string (s->settings, "SkinsDir");
  s->skins = mesh_skins_model_new (skins, s->settings, error);
  if (!s->skins)
    return FALSE;
  s->capes = mesh_cape_cache_new ("cache/capes", s->session);

  g_autofree gchar *accounts = g_build_filename (app->directory, "accounts.json", NULL);
  s->accounts = mesh_account_list_new (accounts, TRUE);
  g_autoptr (GError) account_error = NULL;
  if (mesh_account_list_load (s->accounts, &account_error))
    mesh_account_list_enable_refresh (s->accounts, s->session, mesh_build_config.msa_client_id);
  else
    {
      g_warning ("Accounts: %s", account_error->message);
      g_propagate_error (error, g_steal_pointer (&account_error));
      return FALSE;
    }

  g_autofree gchar *primary = setting_string (s->settings, "InstanceDir");
  g_autofree gchar *group_file = g_build_filename (primary, "instgroups.json", NULL);
  MeshInstanceProvider provider = mesh_minecraft_instance_provider_shared (app->directory, s->metadata, s->session, s->cache);
  s->instances = mesh_instance_list_new (s->settings, primary, group_file, &provider, error);
  if (!s->instances)
    return FALSE;
  g_signal_connect (s->icons, "icon-renamed", G_CALLBACK (icon_renamed), app);
  s->runtimes = mesh_java_install_list_new (s->settings, s->checker_jar, s->binary_directory);
  if (mesh_build_config.news_rss_url && *mesh_build_config.news_rss_url)
    s->news = mesh_news_checker_new (s->session, mesh_build_config.news_rss_url);
  if (mesh_build_config.notification_url && *mesh_build_config.notification_url)
    {
      MeshNotificationOptions options = { mesh_build_config.notification_url, mesh_build_config.version_channel,
                                          mesh_build_config.build_platform, mesh_build_config.full_version };
      s->notifications = mesh_notification_checker_new (s->session, s->cache, &options);
    }
  return TRUE;
}

static void
window_removed (GtkApplication *gtk, GtkWindow *window, MeshApplication *app)
{
  if (window == app->main)
    {
      app->main = NULL;
      mesh_mac_menu_bar_update (gtk, app->services.settings, NULL);
    }
  if (window == app->wizard)
    app->wizard = NULL;
  GHashTableIter it;
  gpointer value;
  g_hash_table_iter_init (&it, app->windows);
  while (g_hash_table_iter_next (&it, NULL, &value))
    if (value == window)
      {
        g_hash_table_iter_remove (&it);
        break;
      }
}

GtkWindow *
mesh_application_main (MeshApplication *app, gboolean present)
{
  if (!app->main)
    app->main = mesh_main_window_new (app, &app->services);
  if (present)
    gtk_window_present (app->main);
  return app->main;
}

static void
settings_closed (GtkWindow *window, MeshApplication *app)
{
  (void) window;
  if (app->main)
    mesh_main_window_refresh (app->main);
}

static gboolean
reload_instance_settings (GtkWindow *dialog, GtkWindow *parent)
{
  (void) dialog;
  mesh_instance_window_reload_settings (parent);
  return FALSE;
}

void
mesh_application_show_settings (MeshApplication *app, GtkWindow *parent, const gchar *page)
{
  const MeshServices *s = &app->services;
  MeshPageSpec pages[] = {
    mesh_launcher_page_new (s->settings, app->root, mesh_application_restart, app),
    mesh_minecraft_page_new (s->settings),
    mesh_java_page_new (s->settings, s->runtimes, s->session, s->checker_jar, s->binary_directory, s->ram),
    mesh_custom_commands_page_new (s->settings),
    mesh_proxy_page_new (s->settings, apply_proxy, app),
    mesh_external_tools_page_new (s->settings),
    mesh_paste_ee_page_new (s->settings),
  };
  const gchar *icons[] = {
    "launcher", "minecraft", "java", "custom-commands", "proxy", "externaltools", "log"
  };
  G_STATIC_ASSERT (G_N_ELEMENTS (icons) == G_N_ELEMENTS (pages));
  for (guint i = 0; i < G_N_ELEMENTS (pages); ++i)
    pages[i].icon_name = icons[i];
  GtkWindow *window = mesh_page_dialog_new_full (parent, C_ ("MainWindow|", "Preferences"), s->settings, pages, G_N_ELEMENTS (pages),
                                                 page ? page : pages[0].id, "SettingsGeometry");
  mesh_gui_set_window_theme (window, s->themes);
  mesh_page_container_set_theme (mesh_page_dialog_container (window), s->themes);
  gtk_window_set_application (window, s->gtk);
  gtk_window_set_modal (window, parent != NULL);
  g_signal_connect (window, "destroy", G_CALLBACK (settings_closed), app);
  if (parent)
    g_signal_connect_object (window, "close-request", G_CALLBACK (reload_instance_settings), parent, G_CONNECT_AFTER);
  gtk_window_present (window);
}

GtkWindow *
mesh_application_open_accounts (MeshApplication *app, GtkWindow *parent, const gchar *id)
{
  const MeshServices *s = &app->services;
  GtkWindow *window = mesh_accounts_dialog_new (parent, s->accounts, s->skins, s->capes, s->settings, s->session, id);
  gtk_window_set_application (window, s->gtk);
  gtk_window_set_modal (window, parent != NULL);
  gtk_window_present (window);
  return window;
}

void
mesh_application_show_accounts (MeshApplication *app, GtkWindow *parent)
{
  mesh_application_open_accounts (app, parent, NULL);
}

GtkWindow *
mesh_application_show_instance (MeshApplication *app, MeshInstance *instance, const gchar *page)
{
  const gchar *id = mesh_instance_id (instance);
  GtkWindow *window = g_hash_table_lookup (app->windows, id);
  if (!window)
    {
      window = mesh_instance_window_new (app, &app->services, instance);
      g_hash_table_insert (app->windows, g_strdup (id), window);
    }
  if (page)
    mesh_instance_window_select (window, page);
  gtk_window_present (window);
  return window;
}

static void
launch_finished (MeshTask *task, gpointer data)
{
  MeshApplication *app = data;
  MeshInstance *instance = g_object_get_data (G_OBJECT (task), "mesh-launch-instance");
  const gchar *id = mesh_instance_id (instance);
  GtkWindow *console = g_hash_table_lookup (app->windows, id);
  MeshTaskState state = mesh_task_state (task);
  if (state == MESH_TASK_SUCCEEDED && console && mesh_instance_setting_boolean (instance, "AutoCloseConsole"))
    gtk_window_close (console);
  if (state == MESH_TASK_FAILED)
    {
      const GError *error = mesh_task_error (task);
      if (error)
        g_message ("Launch of %s: %s", id, error->message);
      if (mesh_instance_setting_boolean (instance, "ShowConsoleOnError"))
        console = mesh_application_show_instance (app, instance, "console");
      GtkWindow *parent = console ? console : app->main;
      if (parent && error)
        mesh_custom_message_box_show (GTK_WIDGET (parent), _ ("Error"), error->message);
      if (!gtk_application_get_windows (app->services.gtk))
        app->status = 1;
    }
  g_hash_table_remove (app->controllers, id);
  g_application_release (G_APPLICATION (app->services.gtk));
}

static void
launch_instance (MeshApplication *app, MeshInstance *instance, GtkWindow *parent, gboolean online, gboolean demo, const gchar *profile, const gchar *offline_name, MeshQuickPlayTarget *quick_play, MeshProfiler *profiler)
{
  const gchar *id = mesh_instance_id (instance);
  if (g_hash_table_contains (app->controllers, id) || mesh_instance_is_running (instance))
    {
      if (mesh_instance_is_running (instance))
        mesh_application_show_instance (app, instance, "console");
      return;
    }
  if (!mesh_instance_can_launch (instance))
    {
      if (mesh_instance_can_edit (instance))
        mesh_application_show_instance (app, instance, NULL);
      return;
    }

  GtkWindow *console = g_hash_table_lookup (app->windows, id);
  g_autoptr (GError) error = NULL;
  if (console && !mesh_instance_window_save (console, &error))
    {
      if (error)
        mesh_custom_message_box_show (GTK_WIDGET (console), _ ("Error"), error->message);
      return;
    }
  g_autoptr (MeshMinecraftAccount) account = profile ? mesh_account_list_find_id (app->services.accounts, profile) : NULL;
  if (profile && !account)
    account = mesh_account_list_find_profile (app->services.accounts, profile);
  if (profile && !account)
    {
      g_autofree gchar *description = mesh_format (C_ ("MainWindow|", "Account '%1' could not be found."), (const gchar *[]){ profile, NULL });
      mesh_custom_message_box_show (GTK_WIDGET (parent ? parent : mesh_application_main (app, TRUE)), _ ("Error"), description);
      return;
    }

  g_autoptr (MeshTask) controller = mesh_launch_controller_new (app, &app->services, instance,
                                                                console ? console : parent, online, demo, account, offline_name, quick_play, profiler);
  g_object_set_data_full (G_OBJECT (controller), "mesh-launch-instance", g_object_ref (instance), g_object_unref);
  g_signal_connect (controller, "finished", G_CALLBACK (launch_finished), app);
  g_hash_table_insert (app->controllers, g_strdup (id), g_object_ref (controller));
  g_application_hold (G_APPLICATION (app->services.gtk));
  if (!mesh_task_start (controller))
    {
      g_hash_table_remove (app->controllers, id);
      g_application_release (G_APPLICATION (app->services.gtk));
    }
}

void
mesh_application_launch (MeshApplication *app, MeshInstance *instance, GtkWindow *parent, gboolean online, gboolean demo, const gchar *profile, const gchar *offline_name, MeshQuickPlayTarget *quick_play)
{
  launch_instance (app, instance, parent, online, demo, profile, offline_name, quick_play, NULL);
}

void
mesh_application_launch_profiled (MeshApplication *app, MeshInstance *instance, GtkWindow *parent, gboolean online, MeshProfiler *profiler)
{
  launch_instance (app, instance, parent, online, FALSE, NULL, NULL, NULL, profiler);
}

void
mesh_application_kill (MeshApplication *app, MeshInstance *instance)
{
  MeshTask *controller = g_hash_table_lookup (app->controllers, mesh_instance_id (instance));
  if (controller)
    mesh_launch_controller_kill (controller);
}

static void
install_menu_entry (MeshApplication *app)
{
#if !defined(__APPLE__) && !defined(G_OS_WIN32)
  g_autoptr (GError) error = NULL;
  if (!mesh_desktop_menu_update (app->root, setting_boolean (app->services.settings, "ApplicationsMenuEntry"), NULL, &error))
    g_message ("Desktop launcher: %s", error->message);
#else
  (void) app;
#endif
}

static void
startup_finished (gpointer data)
{
  MeshApplication *app = data;
  app->wizard = NULL;
  gboolean requested = !g_queue_is_empty (&app->pending);
  StartupRequest *request;
  while ((request = g_queue_pop_head (&app->pending)))
    {
      g_autoptr (MeshInstance) instance = request->instance ? mesh_instance_list_find (app->services.instances, request->instance) : NULL;
      if (instance)
        {
          g_autoptr (MeshQuickPlayTarget) target = request->server ? mesh_quick_play_multiplayer (request->server) : request->world ? mesh_quick_play_singleplayer (request->world)
                                                                                                                                    : NULL;
          mesh_application_launch (app, instance, app->main, !request->offline, FALSE, request->profile, request->name, target);
        }
      else
        {
          GtkWindow *window = mesh_application_main (app, TRUE);
          if (request->instance)
            {
              g_autofree gchar *message = mesh_format (C_ ("MainWindow|", "Instance '%1' could not be found."), (const gchar *[]){ request->instance, NULL });
              mesh_custom_message_box_show (GTK_WIDGET (window), _ ("Error"), message);
            }
        }
      if (request->import)
        mesh_main_window_add_instance (mesh_application_main (app, TRUE), request->import);
      startup_request_free (request);
    }
  if (!requested)
    mesh_application_main (app, TRUE);
}

static gboolean
begin_request (MeshApplication *app, StartupRequest *request, GError **error)
{
  if (!app->initialized)
    {
      if (!initialize (app, error))
        {
          startup_request_free (request);
          return FALSE;
        }
      app->initialized = TRUE;
      install_menu_entry (app);
      const MeshServices *s = &app->services;
      app->wizard = mesh_setup_wizard_new (s->gtk, s->settings, s->runtimes, s->checker_jar,
                                          s->binary_directory, s->ram, startup_finished, app);
    }
  g_queue_push_tail (&app->pending, request);
  if (app->wizard)
    gtk_window_present (app->wizard);
  else
    startup_finished (app);
  return TRUE;
}

static gint
command_line (GApplication *gtk, GApplicationCommandLine *line, MeshApplication *app)
{
  (void) gtk;
  g_auto (GStrv) argv = g_application_command_line_get_arguments (line, NULL);
  g_autoptr (GError) error = NULL;
  g_autoptr (GHashTable) args = mesh_command_parse (&command, (const gchar *const *) argv, &error);
  if (!args || !valid_request (args, &error))
    {
      g_application_command_line_printerr (line, "%s\n", error->message);
      return 1;
    }
  StartupRequest *request = g_new0 (StartupRequest, 1);
  request->instance = g_strdup (argument (args, "launch"));
  request->profile = g_strdup (argument (args, "profile"));
  request->server = g_strdup (argument (args, "server"));
  request->world = g_strdup (argument (args, "world"));
  request->name = g_strdup (argument (args, "name"));
  request->offline = flag (args, "offline");
  const gchar *file = argument (args, "import");
  request->import = canonical_filename (file ? file : argument (args, "archive"), g_application_command_line_get_cwd (line));
  if (begin_request (app, request, &error))
    return 0;
  g_application_command_line_printerr (line, "%s\n", error->message);
  app->status = 1;
  return 1;
}

static void
activate (GApplication *gtk, MeshApplication *app)
{
  (void) gtk;
  g_autoptr (GError) error = NULL;
  if (!begin_request (app, g_new0 (StartupRequest, 1), &error))
    {
      g_warning ("%s", error->message);
      app->status = 1;
    }
}

static void
open_files (GApplication *gtk, GFile **files, gint count, const gchar *hint, MeshApplication *app)
{
  (void) gtk;
  (void) hint;
  if (!count)
    return;
  StartupRequest *request = g_new0 (StartupRequest, 1);
  request->import = g_file_is_native (files[0]) ? g_file_get_path (files[0]) : g_file_get_uri (files[0]);
  g_autoptr (GError) error = NULL;
  if (!begin_request (app, request, &error))
    {
      g_warning ("%s", error->message);
      app->status = 1;
    }
}

static void
close_windows (MeshApplication *app)
{
  GPtrArray *windows = g_ptr_array_new_with_free_func (g_object_unref);
  for (GList *it = gtk_application_get_windows (app->services.gtk); it; it = it->next)
    g_ptr_array_add (windows, g_object_ref (it->data));
  for (guint i = 0; i < windows->len; ++i)
    {
      GtkWindow *window = windows->pdata[i];
      if (gtk_window_get_application (window) == app->services.gtk)
        gtk_window_close (window);
    }
  g_ptr_array_unref (windows);
}

static void
quit_action (GSimpleAction *action, GVariant *value, gpointer data)
{
  (void) action;
  (void) value;
  close_windows (data);
}

static void
preferences_action (GSimpleAction *action, GVariant *value, gpointer data)
{
  (void) action;
  (void) value;
  MeshApplication *app = data;
  if (app->initialized && !app->wizard)
    mesh_application_show_settings (app, mesh_application_main (app, TRUE), NULL);
}

void
mesh_application_restart (gpointer data)
{
  MeshApplication *app = data;
  app->restart = TRUE;
  close_windows (app);
}

static gchar *
program_path (const gchar *argv0)
{
#ifdef __APPLE__
  uint32_t length = 0;
  _NSGetExecutablePath (NULL, &length);
  g_autofree gchar *native = g_malloc (MAX (length, 1));
  if (length && _NSGetExecutablePath (native, &length) == 0)
    return g_canonicalize_filename (native, NULL);
#elif defined(G_OS_WIN32)
  WCHAR native[32768];
  DWORD length = GetModuleFileNameW (NULL, native, G_N_ELEMENTS (native));
  if (length > 0 && length < G_N_ELEMENTS (native))
    return g_utf16_to_utf8 ((gunichar2 *) native, length, NULL, NULL, NULL);
#elif defined(__linux__)
  gchar *native = g_file_read_link ("/proc/self/exe", NULL);
  if (native)
    return native;
#endif
  gchar *found = g_find_program_in_path (argv0);
  return found ? found : g_canonicalize_filename (argv0, NULL);
}

static gchar *
root_path (const gchar *binary)
{
#ifdef __APPLE__
  return g_canonicalize_filename ("../..", binary);
#elif defined(G_OS_WIN32)
  return g_strdup (binary);
#else
  return g_canonicalize_filename ("..", binary);
#endif
}

static gchar *
resources_path (const gchar *binary)
{
  if (g_str_equal (binary, MESH_BUILD_BINARY))
    return g_strdup (MESH_BUILD_RESOURCES);
#ifdef __APPLE__
  const gchar *relative = "../Resources/share/meshmc";
#else
  const gchar *relative = "../share/meshmc";
#endif
  g_autofree gchar *path = g_canonicalize_filename (relative, binary);
  g_autofree gchar *runtime = g_build_filename (path, "loaders.cache.in", NULL);
  return g_file_test (runtime, G_FILE_TEST_IS_REGULAR) ? g_steal_pointer (&path) : g_strdup (MESH_INSTALLED_RESOURCES);
}

static gchar *
locale_path (const gchar *binary)
{
  if (g_str_equal (binary, MESH_BUILD_BINARY))
    return g_strdup (MESH_BUILD_LOCALE);
#ifdef __APPLE__
  g_autofree gchar *path = g_canonicalize_filename ("../Resources/share/locale", binary);
#elif defined(G_OS_WIN32)
  g_autofree gchar *path = g_canonicalize_filename ("../share/locale", binary);
#endif
#if defined(__APPLE__) || defined(G_OS_WIN32)
  if (g_file_test (path, G_FILE_TEST_IS_DIR))
    return g_steal_pointer (&path);
#endif
  return g_strdup (MESH_INSTALLED_LOCALE);
}

static void
set_packaged_runtime (MeshApplication *app)
{
  g_autofree gchar *template = g_build_filename (app->resources, "loaders.cache.in", NULL);
  g_autofree gchar *cache = NULL;
  if (!g_file_get_contents (template, &cache, NULL, NULL))
    return;
#ifdef __APPLE__
  const gchar *relative_lib = "../Frameworks";
#else
  const gchar *relative_lib = "../lib";
#endif
  g_autofree gchar *libs = g_canonicalize_filename (relative_lib, app->binary);
  g_autofree gchar *gio = g_build_filename (libs, "gio", "modules", NULL);
  g_setenv ("GIO_EXTRA_MODULES", gio, FALSE);
  g_autofree gchar *share = g_path_get_dirname (app->resources);
  g_autofree gchar *schemas = g_build_filename (share, "glib-2.0", "schemas", NULL);
  g_setenv ("GSETTINGS_SCHEMA_DIR", schemas, FALSE);
  const gchar *system_share = g_getenv ("XDG_DATA_DIRS");
  g_autofree gchar *data_dirs = system_share && *system_share ? g_strjoin (G_SEARCHPATH_SEPARATOR_S, share, system_share, NULL) : g_strdup (share);
  g_setenv ("XDG_DATA_DIRS", data_dirs, TRUE);
  if (g_getenv ("GDK_PIXBUF_MODULE_FILE"))
    return;
  g_strdelimit (libs, "\\", '/');
  g_autofree gchar *escaped = g_strescape (libs, NULL);
  g_auto (GStrv) parts = g_strsplit (cache, "@MESH_LIB@", -1);
  g_autofree gchar *modules = g_strjoinv (escaped, parts);
  g_autofree gchar *hash = g_compute_checksum_for_string (G_CHECKSUM_SHA256, modules, -1);
  g_autofree gchar *name = g_strconcat ("pixbuf-loaders-", hash, ".cache", NULL);
  g_autofree gchar *path = g_build_filename (app->directory, "cache", name, NULL);
  g_autoptr (GBytes) text = g_bytes_new_static (modules, strlen (modules));
  if (mesh_fs_write (path, text, NULL))
    g_setenv ("GDK_PIXBUF_MODULE_FILE", path, FALSE);
}

static gchar *
data_directory (const gchar *argument_dir, const gchar *binary, const gchar *root)
{
  if (argument_dir && *argument_dir)
    return g_canonicalize_filename (argument_dir, NULL);
#ifdef __APPLE__
  (void) root;
  g_autofree gchar *marker = g_build_filename (binary, "dontmovemacdata", NULL);
  if (g_file_test (marker, G_FILE_TEST_IS_REGULAR))
    return g_strdup (binary);
  return g_build_filename (g_get_home_dir (), "Library", "Application Support", mesh_build_config.launcher_name, NULL);
#else
#ifdef G_OS_WIN32
  const gchar *portable_root = binary;
  (void) root;
#else
  const gchar *portable_root = root;
  (void) binary;
#endif
  g_autofree gchar *marker = g_build_filename (portable_root, "portable.txt", NULL);
  return g_file_test (marker, G_FILE_TEST_IS_REGULAR) ? g_strdup (portable_root) : g_build_filename (g_get_user_data_dir (), mesh_build_config.launcher_name, NULL);
#endif
}

static void
set_build_jar (const gchar *environment, const gchar *name, const gchar *embedded, const gchar *binary)
{
  if (g_getenv (environment))
    return;
  g_autofree gchar *path = mesh_java_find_launch_jar (binary, name);
  if (!path && g_str_equal (binary, MESH_BUILD_BINARY) && g_file_test (embedded, G_FILE_TEST_IS_REGULAR))
    path = g_strdup (embedded);
  if (path)
    g_setenv (environment, path, FALSE);
}

static void
application_clear (MeshApplication *app)
{
  MeshServices *s = &app->services;
  g_cancellable_cancel (app->cancel);
  if (s->instances)
    mesh_instance_list_save (s->instances, NULL);
  if (s->cache)
    mesh_http_cache_save (s->cache, NULL);
  if (s->settings)
    mesh_settings_save (s->settings, NULL);

  g_clear_object (&s->gtk);
  g_clear_pointer (&app->windows, g_hash_table_unref);
  g_clear_pointer (&app->controllers, g_hash_table_unref);
  g_queue_clear_full (&app->pending, (GDestroyNotify) startup_request_free);
  g_clear_object (&s->runtimes);
  g_clear_object (&s->notifications);
  g_clear_object (&s->news);
  g_clear_object (&s->accounts);
  g_clear_object (&s->capes);
  g_clear_object (&s->skins);
  g_clear_object (&s->instances);
  g_clear_object (&s->icons);
  g_clear_object (&s->themes);
  g_clear_object (&s->metadata);
  g_clear_object (&s->cache);
  g_clear_object (&s->session);
  g_clear_object (&s->settings);
  g_clear_object (&app->cancel);
  if (app->log)
    {
      g_log_set_default_handler (g_log_default_handler, NULL);
      fclose (app->log);
    }
  g_free (app->program);
  g_free (app->binary);
  g_free (app->root);
  g_free (app->directory);
  g_free (app->resources);
  g_free (app->checker_jar);
}

gint
mesh_application_run (gint argc, gchar **argv)
{
  MeshApplication app = { 0 };
  g_autofree gchar *program = program_path (argv[0]);
  g_autofree gchar *binary = g_path_get_dirname (program);
  g_autofree gchar *locales = locale_path (binary);
  mesh_i18n_init (locales);

  g_autoptr (GError) error = NULL;
  g_autoptr (GHashTable) args = mesh_command_parse (&command, (const gchar *const *) argv, &error);
  if (!args)
    {
      g_printerr ("CommandLineError: %s\nTry '%s -h' to get help on command line parameters.\n", error->message, argv[0]);
      return 1;
    }
  if (flag (args, "help"))
    {
      g_autofree gchar *help = mesh_command_help (&command, argv[0], 2, TRUE);
      g_print ("%s", help);
      return 0;
    }
  if (flag (args, "version"))
    {
      g_autofree gchar *version = mesh_build_config_printable_version ();
      g_print ("Version %s\nGit %s\n", version, mesh_build_config.git_commit);
      return 0;
    }
  if (!valid_request (args, &error))
    {
      g_printerr ("%s\n", error->message);
      return 1;
    }

  g_set_application_name (mesh_build_config.launcher_display_name);
  app.program = g_steal_pointer (&program);
  app.binary = g_steal_pointer (&binary);
  app.root = root_path (app.binary);
  app.directory = data_directory (argument (args, "dir"), app.binary, app.root);
  app.resources = resources_path (app.binary);
  set_packaged_runtime (&app);
  set_build_jar ("MESH_JAVA_CHECK_JAR", "JavaCheck.jar", MESH_BUILD_CHECKER, app.binary);
  set_build_jar ("MESH_JAVA_LAUNCH_JAR", "NewLaunch.jar", MESH_BUILD_LAUNCHER, app.binary);
  app.checker_jar = mesh_java_find_checker_jar (app.binary);
  const gchar *application_id = mesh_desktop_application_id ();
  g_autofree gchar *data_hash = g_compute_checksum_for_string (G_CHECKSUM_SHA256, app.directory, -1);
  g_autofree gchar *custom_id = argument (args, "dir") ? g_strdup_printf ("%s.data%.16s", application_id, data_hash) : NULL;
  app.services.gtk = GTK_APPLICATION (adw_application_new (custom_id ? custom_id : application_id,
                                                           G_APPLICATION_HANDLES_COMMAND_LINE | G_APPLICATION_HANDLES_OPEN));
  app.windows = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, NULL);
  app.controllers = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, g_object_unref);
  app.cancel = g_cancellable_new ();
  g_signal_connect (app.services.gtk, "command-line", G_CALLBACK (command_line), &app);
  g_signal_connect (app.services.gtk, "activate", G_CALLBACK (activate), &app);
  g_signal_connect (app.services.gtk, "open", G_CALLBACK (open_files), &app);
  g_signal_connect (app.services.gtk, "window-removed", G_CALLBACK (window_removed), &app);
  const GActionEntry actions[] = {
    { .name = "quit", .activate = quit_action },
    { .name = "preferences", .activate = preferences_action },
  };
  g_action_map_add_action_entries (G_ACTION_MAP (app.services.gtk), actions, G_N_ELEMENTS (actions), &app);
#ifdef __APPLE__
  const gchar *quit = "<Meta>q", *preferences = "<Meta>comma";
#else
  const gchar *quit = "<Control>q", *preferences = "<Control>comma";
#endif
  gtk_application_set_accels_for_action (app.services.gtk, "app.quit", (const gchar *[]){ quit, NULL });
  gtk_application_set_accels_for_action (app.services.gtk, "app.preferences", (const gchar *[]){ preferences, NULL });

  gint result = g_application_run (G_APPLICATION (app.services.gtk), argc, argv);
  if (app.restart)
    {
      const gchar *restart[] = { app.program, "--dir", app.directory, NULL };
      if (!mesh_desktop_run (restart, app.binary, NULL, &error))
        {
          g_printerr ("%s\n", error->message);
          result = 1;
        }
    }
  if (app.status)
    result = app.status;
  application_clear (&app);
  return result;
}
