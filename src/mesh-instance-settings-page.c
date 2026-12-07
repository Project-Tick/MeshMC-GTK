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

#include "mesh-dialogs.h"
#include "mesh-direct-java-launch.h"
#include "mesh-java-common.h"
#include "mesh-settings-page.h"
#include "mesh-version-filter-data.h"

enum
{
  JAVA_LOCATION,
  JAVA_ARGUMENTS,
  MEMORY,
  WINDOW,
  CONSOLE,
  NATIVE,
  LAUNCH_METHOD_GROUP,
  GAME_TIME,
  QUICK_PLAY,
  DATA_PACKS,
  GROUP_COUNT,
};

typedef enum
{
  FIELD_BOOL,
  FIELD_INT,
  FIELD_TEXT,
  FIELD_POLICY
} FieldKind;
typedef enum
{
  JAVA_PATH,
  JVM_ARGS,
  MEMORY_MIN,
  MEMORY_MAX,
  PERMGEN,
  MAXIMIZED,
  WIDTH,
  HEIGHT,
  SHOW_CONSOLE,
  CLOSE_CONSOLE,
  ERROR_CONSOLE,
  GLFW,
  OPENAL,
  LAUNCH_METHOD,
  SHOW_TIME,
  RECORD_TIME,
  DATA_PATH,
  FIELD_COUNT,
} FieldId;

typedef struct
{
  guint group;
  FieldKind kind;
  const gchar *key, *label;
  gint min, max;
} FieldSpec;

static const FieldSpec fields[FIELD_COUNT] = {
  [JAVA_PATH] = { JAVA_LOCATION, FIELD_TEXT, "JavaPath", NC_ ("InstanceSettingsPage|", "Java path:"), 0, 0 },
  [JVM_ARGS] = { JAVA_ARGUMENTS, FIELD_TEXT, "JvmArgs", NC_ ("InstanceSettingsPage|", "Java arguments"), 0, 0 },
  [MEMORY_MIN] = { MEMORY, FIELD_INT, "MinMemAlloc", NC_ ("InstanceSettingsPage|", "Minimum memory allocation:"), 128, 65536 },
  [MEMORY_MAX] = { MEMORY, FIELD_INT, "MaxMemAlloc", NC_ ("InstanceSettingsPage|", "Maximum memory allocation:"), 128, 65536 },
  [PERMGEN] = { MEMORY, FIELD_INT, "PermGen", NC_ ("InstanceSettingsPage|", "PermGen:"), 64, 999999999 },
  [MAXIMIZED] = { WINDOW, FIELD_BOOL, "LaunchMaximized", NC_ ("InstanceSettingsPage|", "Start Minecraft maximized?"), 0, 0 },
  [WIDTH] = { WINDOW, FIELD_INT, "MinecraftWinWidth", NC_ ("InstanceSettingsPage|", "Window width:"), MESH_GAME_WINDOW_MIN_SIZE, MESH_GAME_WINDOW_MAX_SIZE },
  [HEIGHT] = { WINDOW, FIELD_INT, "MinecraftWinHeight", NC_ ("InstanceSettingsPage|", "Window height:"), MESH_GAME_WINDOW_MIN_SIZE, MESH_GAME_WINDOW_MAX_SIZE },
  [SHOW_CONSOLE] = { CONSOLE, FIELD_BOOL, "ShowConsole", NC_ ("InstanceSettingsPage|", "Show console while the game is running?"), 0, 0 },
  [CLOSE_CONSOLE] = { CONSOLE, FIELD_BOOL, "AutoCloseConsole", NC_ ("InstanceSettingsPage|", "Automatically close console when the game quits?"), 0, 0 },
  [ERROR_CONSOLE] = { CONSOLE, FIELD_BOOL, "ShowConsoleOnError", NC_ ("InstanceSettingsPage|", "Show console when the game crashes?"), 0, 0 },
  [GLFW] = { NATIVE, FIELD_BOOL, "UseNativeGLFW", NC_ ("InstanceSettingsPage|", "Use system installation of GLFW"), 0, 0 },
  [OPENAL] = { NATIVE, FIELD_BOOL, "UseNativeOpenAL", NC_ ("InstanceSettingsPage|", "Use system installation of OpenAL"), 0, 0 },
  [LAUNCH_METHOD] = { LAUNCH_METHOD_GROUP, FIELD_POLICY, "MCLaunchMethod", NC_ ("InstanceSettingsPage|", "Launch method"), 0, 0 },
  [SHOW_TIME] = { GAME_TIME, FIELD_BOOL, "ShowGameTime", NC_ ("InstanceSettingsPage|", "Show time spent playing this instance"), 0, 0 },
  [RECORD_TIME] = { GAME_TIME, FIELD_BOOL, "RecordGameTime", NC_ ("InstanceSettingsPage|", "Record time spent playing this instance"), 0, 0 },
  [DATA_PATH] = { DATA_PACKS, FIELD_TEXT, "GlobalDataPacksPath", NC_ ("InstanceSettingsPage|", "Folder (relative to .minecraft):"), 0, 0 },
};

static const gchar *const group_keys[] = {
  "OverrideJavaLocation",
  "OverrideJavaArgs",
  "OverrideMemory",
  "OverrideWindow",
  "OverrideConsole",
  "OverrideNativeWorkarounds",
  "OverrideMCLaunchMethod",
  "OverrideGameTime",
  "JoinWorldOnLaunch",
  "GlobalDataPacksEnabled",
};
static const gchar *const group_titles[] = {
  NC_ ("InstanceSettingsPage|", "Java installation"),
  NC_ ("InstanceSettingsPage|", "Java arguments"),
  NC_ ("InstanceSettingsPage|", "Memory"),
  NC_ ("InstanceSettingsPage|", "Game Window"),
  NC_ ("InstanceSettingsPage|", "Console Settings"),
  NC_ ("InstanceSettingsPage|", "Native libraries"),
  NC_ ("InstanceSettingsPage|", "Override the global launch method"),
  NC_ ("InstanceSettingsPage|", "Override global game time settings"),
  NC_ ("InstanceSettingsPage|", "Set a world to join on launch"),
  NC_ ("InstanceSettingsPage|", "Global data packs folder"),
};

static const gchar *const launch_policy_labels[MESH_MINECRAFT_LAUNCH_POLICY_COUNT] = {
  [MESH_MINECRAFT_LAUNCH_AUTO] = NC_ ("MinecraftLaunchMethod|", "Automatic"),
  [MESH_MINECRAFT_LAUNCH_LAUNCHER_PART] = NC_ ("MinecraftLaunchMethod|", "Launcher part"),
  [MESH_MINECRAFT_LAUNCH_DIRECT] = NC_ ("MinecraftLaunchMethod|", "Direct Java"),
};

static void
launch_policy_texts (const gchar *labels[MESH_MINECRAFT_LAUNCH_POLICY_COUNT + 1])
{
  for (guint policy = 0; policy < MESH_MINECRAFT_LAUNCH_POLICY_COUNT; ++policy)
    labels[policy] = g_dpgettext2 (GETTEXT_PACKAGE, "MinecraftLaunchMethod|", launch_policy_labels[policy]);
  labels[MESH_MINECRAFT_LAUNCH_POLICY_COUNT] = NULL;
}

typedef struct
{
  MeshInstance *instance;
  MeshJavaInstallList *runtimes;
  gchar *checker_jar, *binary_dir;
  AdwViewStack *tabs;
  GtkWidget *groups[GROUP_COUNT], *options[GROUP_COUNT], *fields[FIELD_COUNT];
  GtkWidget *java_test, *global_button, *permgen_note, *commands, *commands_tab;
  GtkCheckButton *server_radio, *world_radio;
  GtkEditable *server;
  GtkDropDown *worlds;
  void (*open_global) (GtkWindow *, const gchar *, gpointer);
  gpointer data;
  gboolean testing, supports_worlds;
} InstanceSettingsPage;

static InstanceSettingsPage *
view_for (GtkWidget *page)
{
  return g_object_get_data (G_OBJECT (page), "mesh-instance-settings");
}

static void
free_view (gpointer data)
{
  InstanceSettingsPage *view = data;
  g_object_unref (view->instance);
  g_object_unref (view->runtimes);
  g_free (view->checker_jar);
  g_free (view->binary_dir);
  g_free (view);
}

static GtkWindow *
window_for (GtkWidget *page)
{
  GtkRoot *root = gtk_widget_get_root (page);
  return GTK_IS_WINDOW (root) ? GTK_WINDOW (root) : NULL;
}

static gboolean
active (InstanceSettingsPage *view, guint group)
{
  return adw_switch_row_get_active (ADW_SWITCH_ROW (view->groups[group]));
}

static const gchar *
field_text (InstanceSettingsPage *view, FieldId field)
{
  return gtk_editable_get_text (GTK_EDITABLE (view->fields[field]));
}

static gint
field_number (InstanceSettingsPage *view, FieldId field)
{
  return (gint) adw_spin_row_get_value (ADW_SPIN_ROW (view->fields[field]));
}

static gboolean
set (InstanceSettingsPage *view, const gchar *key, GVariant *value, GError **error)
{
  return mesh_instance_set_setting (view->instance, key, value, error);
}

static GVariant *
field_value (InstanceSettingsPage *view, FieldId field)
{
  switch (fields[field].kind)
    {
    case FIELD_BOOL:
      return g_variant_new_boolean (adw_switch_row_get_active (ADW_SWITCH_ROW (view->fields[field])));
    case FIELD_INT:
      if (field == MEMORY_MIN || field == MEMORY_MAX)
        {
          gint min = field_number (view, MEMORY_MIN), max = field_number (view, MEMORY_MAX);
          return g_variant_new_int64 (field == MEMORY_MIN ? MIN (min, max) : MAX (min, max));
        }
      return g_variant_new_int64 (field_number (view, field));
    case FIELD_TEXT:
      if (field == DATA_PATH)
        {
          g_autofree gchar *trimmed = g_strstrip (g_strdup (field_text (view, field)));
          return g_variant_new_string (trimmed);
        }
      return g_variant_new_string (field_text (view, field));
    case FIELD_POLICY:
      return g_variant_new_string (mesh_minecraft_launch_policy_value (
          (MeshMinecraftLaunchPolicy) adw_combo_row_get_selected (ADW_COMBO_ROW (view->fields[field]))));
    }
  return NULL;
}

static gboolean
apply (GtkWidget *page, GError **error)
{
  InstanceSettingsPage *view = view_for (page);
  for (guint i = 0; i < GROUP_COUNT; ++i)
    if (view->groups[i] && !set (view, group_keys[i], g_variant_new_boolean (active (view, i)), error))
      return FALSE;
  for (guint i = 0; i < FIELD_COUNT; ++i)
    if (view->fields[i] && !set (view, fields[i].key,
                                 (active (view, fields[i].group) || i == DATA_PATH) ? field_value (view, i) : NULL, error))
      return FALSE;
  gboolean commands = mesh_custom_commands_checked (view->commands);
  gboolean join_world = view->supports_worlds && gtk_check_button_get_active (view->world_radio);
  GtkStringObject *world = gtk_drop_down_get_selected_item (view->worlds);
  return set (view, "OverrideJava", NULL, error) && set (view, "OverrideCommands", g_variant_new_boolean (commands), error) && set (view, "PreLaunchCommand", commands ? g_variant_new_string (mesh_custom_commands_prelaunch (view->commands)) : NULL, error) && set (view, "WrapperCommand", commands ? g_variant_new_string (mesh_custom_commands_wrapper (view->commands)) : NULL, error) && set (view, "PostExitCommand", commands ? g_variant_new_string (mesh_custom_commands_postexit (view->commands)) : NULL, error) && set (view, "JoinServerOnLaunch", g_variant_new_boolean (!join_world), error) && set (view, "JoinSingleplayerWorldOnLaunch", g_variant_new_boolean (join_world), error) && set (view, "JoinServerOnLaunchAddress", join_world ? NULL : g_variant_new_string (gtk_editable_get_text (view->server)), error) && set (view, "JoinSingleplayerWorldOnLaunchName", join_world ? g_variant_new_string (world ? gtk_string_object_get_string (world) : "") : NULL, error);
}

static gboolean
visible (GtkWidget *page)
{
  return !mesh_instance_is_running (view_for (page)->instance);
}

static gboolean
quick_play_worlds (MeshInstance *instance)
{
  if (!MESH_IS_MINECRAFT_INSTANCE (instance))
    return FALSE;
  g_autoptr (MeshComponent) component = mesh_pack_profile_lookup (mesh_minecraft_instance_profile (MESH_MINECRAFT_INSTANCE (instance)), "net.minecraft");
  MeshVersionFile *patch = component ? mesh_component_patch (component) : NULL;
  g_autoptr (GDateTime) release = patch ? mesh_version_file_time (patch, "releaseTime") : NULL;
  g_autoptr (GDateTime) cutoff = mesh_minecraft_version_date (MESH_MINECRAFT_QUICK_PLAY);
  return release && g_date_time_compare (release, cutoff) >= 0;
}

static void
fill_worlds (InstanceSettingsPage *view)
{
  g_autoptr (GtkStringList) names = gtk_string_list_new (NULL);
  g_autofree gchar *saved = mesh_instance_setting_string (view->instance, "JoinSingleplayerWorldOnLaunchName", "");
  guint selected = GTK_INVALID_LIST_POSITION;
  if (view->supports_worlds)
    {
      MeshWorldList *worlds = mesh_minecraft_instance_worlds (MESH_MINECRAFT_INSTANCE (view->instance), NULL);
      if (worlds)
        {
          mesh_world_list_reload (worlds, NULL);
          GListModel *model = mesh_world_list_model (worlds);
          for (guint i = 0; i < g_list_model_get_n_items (model); ++i)
            {
              g_autoptr (MeshWorld) world = g_list_model_get_item (model, i);
              const gchar *name = mesh_world_folder (world);
              if (g_strcmp0 (name, saved) == 0)
                selected = i;
              gtk_string_list_append (names, name);
            }
        }
      if (*saved && selected == GTK_INVALID_LIST_POSITION)
        {
          selected = g_list_model_get_n_items (G_LIST_MODEL (names));
          gtk_string_list_append (names, saved);
        }
    }
  gtk_drop_down_set_model (view->worlds, G_LIST_MODEL (names));
  gtk_drop_down_set_selected (view->worlds, selected);
}

static gchar *
path_to_test (GtkWidget *page)
{
  InstanceSettingsPage *view = view_for (page);
  return active (view, JAVA_LOCATION) ? g_strdup (field_text (view, JAVA_PATH)) : setting_string (page_settings (page), "JavaPath");
}

static void
update_test (GtkWidget *page)
{
  InstanceSettingsPage *view = view_for (page);
  g_autofree gchar *path = path_to_test (page);
  gtk_widget_set_sensitive (view->java_test, !view->testing && *g_strstrip (path));
}

static void
path_edited (GtkEditable *entry, GtkWidget *page)
{
  (void) entry;
  update_test (page);
}

static void
group_changed (AdwSwitchRow *group, GParamSpec *property, GtkWidget *page)
{
  (void) group;
  (void) property;
  update_test (page);
}

void
mesh_instance_settings_page_reload (GtkWidget *page)
{
  InstanceSettingsPage *view = view_for (page);
  MeshInstance *instance = view->instance;
  gboolean legacy_override = mesh_instance_setting_boolean (instance, "OverrideJava");
  for (guint i = 0; i < GROUP_COUNT; ++i)
    if (view->groups[i])
      adw_switch_row_set_active (ADW_SWITCH_ROW (view->groups[i]),
                                 mesh_instance_setting_boolean (instance, group_keys[i]) || ((i == JAVA_LOCATION || i == JAVA_ARGUMENTS) && legacy_override));
  gint min = mesh_instance_setting_integer (instance, "MinMemAlloc"), max = mesh_instance_setting_integer (instance, "MaxMemAlloc");
  for (guint i = 0; i < FIELD_COUNT; ++i)
    {
      GtkWidget *widget = view->fields[i];
      if (!widget)
        continue;
      switch (fields[i].kind)
        {
        case FIELD_TEXT:
          {
            g_autofree gchar *value = mesh_instance_setting_string (instance, fields[i].key, "");
            gtk_editable_set_text (GTK_EDITABLE (widget), value);
            break;
          }
        case FIELD_INT:
          {
            gint64 value = mesh_instance_setting_integer (instance, fields[i].key);
            if (i == WIDTH || i == HEIGHT)
              value = mesh_minecraft_window_dimension (value, i == WIDTH);
            else if (i == MEMORY_MIN || i == MEMORY_MAX)
              value = i == MEMORY_MIN ? MIN (min, max) : MAX (min, max);
            adw_spin_row_set_value (ADW_SPIN_ROW (widget), value);
            break;
          }
        case FIELD_BOOL:
          adw_switch_row_set_active (ADW_SWITCH_ROW (widget), mesh_instance_setting_boolean (instance, fields[i].key));
          break;
        case FIELD_POLICY:
          {
            g_autofree gchar *value =
                mesh_instance_setting_string (instance, fields[i].key, mesh_minecraft_launch_policy_value (MESH_MINECRAFT_LAUNCH_AUTO));
            adw_combo_row_set_selected (ADW_COMBO_ROW (widget),
                                        mesh_minecraft_launch_policy_parse (value, MESH_MINECRAFT_LAUNCH_AUTO));
            break;
          }
        }
    }
  gboolean permgen_visible = mesh_instance_setting_boolean (instance, "PermGenVisible");
  gtk_widget_set_visible (view->fields[PERMGEN], permgen_visible);
  gtk_widget_set_visible (view->permgen_note, permgen_visible);
  if (view->commands)
    gtk_box_remove (GTK_BOX (view->commands_tab), view->commands);
  g_autofree gchar *pre = mesh_instance_setting_string (instance, "PreLaunchCommand", "");
  g_autofree gchar *wrapper = mesh_instance_setting_string (instance, "WrapperCommand", "");
  g_autofree gchar *post = mesh_instance_setting_string (instance, "PostExitCommand", "");
  view->commands = mesh_custom_commands_new (TRUE, mesh_instance_setting_boolean (instance, "OverrideCommands"), pre, wrapper, post);
  gtk_box_append (GTK_BOX (view->commands_tab), view->commands);

  view->supports_worlds = quick_play_worlds (instance);
  gtk_widget_set_visible (GTK_WIDGET (view->world_radio), view->supports_worlds);
  gtk_widget_set_visible (GTK_WIDGET (view->worlds), view->supports_worlds);
  gboolean world = view->supports_worlds && mesh_instance_setting_boolean (instance, "JoinSingleplayerWorldOnLaunch");
  gtk_check_button_set_active (world ? view->world_radio : view->server_radio, TRUE);
  g_autofree gchar *server = mesh_instance_setting_string (instance, "JoinServerOnLaunchAddress", "");
  gtk_editable_set_text (view->server, server);
  fill_worlds (view);
  update_test (page);
}

static void
set_permgen_visible (InstanceSettingsPage *view, gboolean visible)
{
  gtk_widget_set_visible (view->fields[PERMGEN], visible);
  gtk_widget_set_visible (view->permgen_note, visible);
  mesh_instance_set_setting (view->instance, "PermGenVisible", g_variant_new_boolean (visible), NULL);
}

static void
version_picked (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) source;
  g_autoptr (GtkWidget) page = data;
  g_autoptr (MeshBaseVersion) version = mesh_version_select_dialog_finish (result, NULL);
  if (MESH_IS_JAVA_INSTALL (version))
    {
      InstanceSettingsPage *view = view_for (page);
      MeshJavaInstall *install = MESH_JAVA_INSTALL (version);
      gtk_editable_set_text (GTK_EDITABLE (view->fields[JAVA_PATH]), mesh_java_install_path (install));
      set_permgen_visible (view, mesh_java_version_requires_permgen (mesh_java_install_version (install)) &&
                                     adw_switch_row_get_active (ADW_SWITCH_ROW (view->groups[MEMORY])));
    }
}

static void
detect (GtkButton *button, GtkWidget *page)
{
  (void) button;
  InstanceSettingsPage *view = view_for (page);
  g_autoptr (MeshVersionProxy) proxy = mesh_java_install_list_proxy (view->runtimes);
  const MeshVersionDialogOptions options = { .title = C_ ("InstanceSettingsPage|", "Select a Java version"), .expand_column = 2 };
  mesh_version_select_dialog_choose (page, MESH_VERSION_LIST (view->runtimes), proxy, &options, NULL, version_picked, g_object_ref (page));
}

static void
file_picked (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (GtkWidget) page = data;
  g_autoptr (GFile) file = gtk_file_dialog_open_finish (GTK_FILE_DIALOG (source), result, NULL);
  g_autofree gchar *path = file ? g_file_get_path (file) : NULL;
  if (path && g_file_test (path, G_FILE_TEST_IS_REGULAR) && g_file_test (path, G_FILE_TEST_IS_EXECUTABLE))
    {
      InstanceSettingsPage *view = view_for (page);
      gtk_editable_set_text (GTK_EDITABLE (view->fields[JAVA_PATH]), path);
      set_permgen_visible (view, TRUE);
    }
}

static void
browse (GtkButton *button, GtkWidget *page)
{
  (void) button;
  g_autoptr (GtkFileDialog) picker = gtk_file_dialog_new ();
  gtk_file_dialog_set_title (picker, C_ ("InstanceSettingsPage|", "Find Java executable"));
  gtk_file_dialog_open (picker, window_for (page), NULL, file_picked, g_object_ref (page));
}

static void
test_finished (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) source;
  g_autoptr (GtkWidget) page = data;
  g_autoptr (MeshJavaCheckResult) checked = mesh_java_test_finish (result, NULL);
  view_for (page)->testing = FALSE;
  update_test (page);
}

static void
test_java (GtkButton *button, GtkWidget *page)
{
  (void) button;
  InstanceSettingsPage *view = view_for (page);
  if (view->testing)
    return;
  if (!view->checker_jar)
    {
      mesh_custom_message_box_show (page, _ ("Java test failure"), _ ("Java executable or checker JAR is missing"));
      return;
    }
  MeshSettings *settings = page_settings (page);
  g_autofree gchar *path = path_to_test (page);
  g_autofree gchar *global_args = setting_string (settings, "JvmArgs");
  gboolean memory = active (view, MEMORY);
  const MeshJavaCheckOptions options = {
    .path = path,
    .checker_jar = view->checker_jar,
    .launcher_binary_directory = view->binary_dir,
    .args = active (view, JAVA_ARGUMENTS) ? field_text (view, JVM_ARGS) : global_args,
    .minimum_memory = memory ? field_number (view, MEMORY_MIN) : setting_integer (settings, "MinMemAlloc"),
    .maximum_memory = memory ? field_number (view, MEMORY_MAX) : setting_integer (settings, "MaxMemAlloc"),
    .permgen = memory ? field_number (view, PERMGEN) : setting_integer (settings, "PermGen"),
  };
  view->testing = TRUE;
  update_test (page);
  mesh_java_test_async (window_for (page), &options, NULL, test_finished, g_object_ref (page));
}

static const gchar *
global_destination (AdwViewStack *tabs)
{
  GtkWidget *tab = adw_view_stack_get_visible_child (tabs);
  return tab ? g_object_get_data (G_OBJECT (tab), "mesh-global-destination") : NULL;
}

static void
tab_changed (AdwViewStack *tabs, GParamSpec *property, InstanceSettingsPage *view)
{
  (void) property;
  gtk_widget_set_visible (view->global_button, view->open_global && global_destination (tabs));
}

static void
open_global (GtkButton *button, GtkWidget *page)
{
  (void) button;
  InstanceSettingsPage *view = view_for (page);
  const gchar *destination = global_destination (view->tabs);
  g_autoptr (GError) error = NULL;
  if (destination && view->open_global)
    {
      if (apply (page, &error))
        view->open_global (window_for (page), destination, view->data);
      else
        mesh_custom_message_box_show (page, C_ ("InstanceSettingsPage|", "Settings"), error->message);
    }
}

static GtkWidget *
tab (InstanceSettingsPage *view, const gchar *id, const gchar *title, const gchar *icon, const gchar *destination, gboolean form)
{
  GtkWidget *widget = form ? adw_preferences_page_new () : gtk_box_new (GTK_ORIENTATION_VERTICAL, 6);
  GtkWidget *page = widget;
  if (!form)
    {
      page = gtk_scrolled_window_new ();
      gtk_scrolled_window_set_policy (GTK_SCROLLED_WINDOW (page), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
      gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (page), widget);
    }
  g_object_set_data (G_OBJECT (page), "mesh-global-destination", (gpointer) destination);
  adw_view_stack_add_titled_with_icon (view->tabs, page, id, g_dpgettext2 (GETTEXT_PACKAGE, "InstanceSettingsPage|", title), icon);
  return widget;
}

static AdwPreferencesGroup *
overridden_group (InstanceSettingsPage *view, GtkWidget *page, guint group)
{
  AdwPreferencesGroup *toggle = page_group (page, NULL);
  view->groups[group] = page_switch (toggle, g_dpgettext2 (GETTEXT_PACKAGE, "InstanceSettingsPage|", group_titles[group]), FALSE);
  AdwPreferencesGroup *fields_group = page_group (page, NULL);
  view->options[group] = GTK_WIDGET (fields_group);
  g_object_bind_property (view->groups[group], "active", fields_group, "sensitive", G_BINDING_SYNC_CREATE);
  return fields_group;
}

static GtkWidget *
button (GtkBox *row, const gchar *title, GCallback callback, GtkWidget *page)
{
  GtkWidget *widget = gtk_button_new_with_label (g_dpgettext2 (GETTEXT_PACKAGE, "InstanceSettingsPage|", title));
  gtk_box_append (row, widget);
  g_signal_connect_object (widget, "clicked", callback, page, 0);
  return widget;
}

MeshPageSpec
mesh_instance_settings_page_new (MeshInstance *instance, MeshSettings *settings, MeshJavaInstallList *runtimes, const gchar *checker_jar, const gchar *binary_dir, gint ram, void (*show_global) (GtkWindow *, const gchar *, gpointer), gpointer data)
{
  GtkWidget *page = gtk_box_new (GTK_ORIENTATION_VERTICAL, 6);
  page_set_settings (page, settings);
  InstanceSettingsPage *view = g_new0 (InstanceSettingsPage, 1);
  view->instance = g_object_ref (instance);
  view->runtimes = g_object_ref (runtimes);
  view->checker_jar = g_strdup (checker_jar);
  view->binary_dir = g_strdup (binary_dir);
  view->open_global = show_global;
  view->data = data;
  g_object_set_data_full (G_OBJECT (page), "mesh-instance-settings", view, free_view);
  view->tabs = ADW_VIEW_STACK (adw_view_stack_new ());
  GtkWidget *switcher = adw_view_switcher_new ();
  adw_view_switcher_set_policy (ADW_VIEW_SWITCHER (switcher), ADW_VIEW_SWITCHER_POLICY_NARROW);
  adw_view_switcher_set_stack (ADW_VIEW_SWITCHER (switcher), view->tabs);
  view->global_button = button (GTK_BOX (page), NC_ ("InstanceSettingsPage|", "Open Global Settings"), G_CALLBACK (open_global), page);
  gtk_widget_set_halign (view->global_button, GTK_ALIGN_START);
  gtk_box_append (GTK_BOX (page), switcher);
  gtk_widget_set_vexpand (GTK_WIDGET (view->tabs), TRUE);
  gtk_box_append (GTK_BOX (page), GTK_WIDGET (view->tabs));
  GtkWidget *java = tab (view, "java", NC_ ("InstanceSettingsPage|", "Java"), "applications-engineering-symbolic", "java-settings", TRUE);
  GtkWidget *window = tab (view, "window", NC_ ("InstanceSettingsPage|", "Game windows"), "video-display-symbolic", "minecraft-settings", TRUE);
  view->commands_tab = tab (view, "commands", NC_ ("InstanceSettingsPage|", "Custom commands"), "utilities-terminal-symbolic", "custom-commands", FALSE);
  GtkWidget *native = tab (view, "native", NC_ ("InstanceSettingsPage|", "Workarounds"), "applications-system-symbolic", NULL, TRUE);
  GtkWidget *misc = tab (view, "misc", NC_ ("InstanceSettingsPage|", "Miscellaneous"), "preferences-system-symbolic", NULL, TRUE);
  GtkWidget *sections[] = { java, java, java, window, window, native, native, misc, misc, misc };
  for (guint i = 0; i < GROUP_COUNT; ++i)
    if (i != DATA_PACKS || MESH_IS_MINECRAFT_INSTANCE (instance))
      overridden_group (view, sections[i], i);
  for (guint i = 0; i < FIELD_COUNT; ++i)
    {
      const FieldSpec *spec = &fields[i];
      if (!view->options[spec->group])
        continue;
      AdwPreferencesGroup *group = ADW_PREFERENCES_GROUP (view->options[spec->group]);
      if (spec->kind == FIELD_BOOL)
        view->fields[i] = page_switch (group, g_dpgettext2 (GETTEXT_PACKAGE, "InstanceSettingsPage|", spec->label), FALSE);
      else if (i == MEMORY_MIN || i == MEMORY_MAX || i == PERMGEN)
        {
          const gchar *tooltip = i == MEMORY_MIN ? C_ ("InstanceSettingsPage|", "The amount of memory Minecraft is started with.") : i == MEMORY_MAX ? C_ ("InstanceSettingsPage|", "The maximum amount of memory Minecraft is allowed to use.")
                                                                                                                                                                  : C_ ("InstanceSettingsPage|", "The amount of memory available to store loaded Java classes.");
          gint maximum = i != PERMGEN && ram > 0 ? MAX (ram, spec->min) : spec->max;
          view->fields[i] = page_memory (group, g_dpgettext2 (GETTEXT_PACKAGE, "InstanceSettingsPage|", spec->label), tooltip,
                                         spec->min, maximum, i == PERMGEN ? 8 : 128, spec->min);
        }
      else if (spec->kind == FIELD_INT)
        view->fields[i] = page_spin (group, g_dpgettext2 (GETTEXT_PACKAGE, "InstanceSettingsPage|", spec->label), spec->min, spec->max, spec->min);
      else if (spec->kind == FIELD_POLICY)
        {
          const gchar *labels[MESH_MINECRAFT_LAUNCH_POLICY_COUNT + 1];
          launch_policy_texts (labels);
          view->fields[i] = page_combo (group, g_dpgettext2 (GETTEXT_PACKAGE, "InstanceSettingsPage|", spec->label), labels,
                                        MESH_MINECRAFT_LAUNCH_AUTO);
        }
      else
        view->fields[i] = page_entry (group, g_dpgettext2 (GETTEXT_PACKAGE, "InstanceSettingsPage|", spec->label), "", FALSE);
    }
  if (view->groups[DATA_PACKS])
    gtk_widget_set_tooltip_text (view->groups[DATA_PACKS], C_ ("InstanceSettingsPage|", "Manage one data pack folder shared by every world. Minecraft only reads data packs from each world's own folder, so this needs a loader such as Paxi or OpenLoader to have any effect. Use the Worlds page to manage a single world's data packs."));
  g_object_bind_property (view->fields[MAXIMIZED], "active", view->fields[WIDTH], "sensitive", G_BINDING_SYNC_CREATE | G_BINDING_INVERT_BOOLEAN);
  g_object_bind_property (view->fields[MAXIMIZED], "active", view->fields[HEIGHT], "sensitive", G_BINDING_SYNC_CREATE | G_BINDING_INVERT_BOOLEAN);
  view->permgen_note = gtk_label_new (C_ ("InstanceSettingsPage|", "Note: Permgen is set automatically by Java 8 and later"));
  gtk_label_set_wrap (GTK_LABEL (view->permgen_note), TRUE);
  adw_preferences_group_add (ADW_PREFERENCES_GROUP (view->options[MEMORY]), view->permgen_note);
  GtkBox *java_actions = GTK_BOX (gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 6));
  button (java_actions, NC_ ("InstanceSettingsPage|", "Auto-detect..."), G_CALLBACK (detect), page);
  button (java_actions, NC_ ("InstanceSettingsPage|", "Browse..."), G_CALLBACK (browse), page);
  adw_preferences_group_add (ADW_PREFERENCES_GROUP (view->options[JAVA_LOCATION]), GTK_WIDGET (java_actions));
  GtkBox *test = GTK_BOX (gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 6));
  view->java_test = button (test, NC_ ("InstanceSettingsPage|", "Test Java Settings"), G_CALLBACK (test_java), page);
  gtk_widget_set_tooltip_text (view->java_test, C_ ("InstanceSettingsPage|", "Test Java with the settings this instance would use, including the global ones it doesn't override."));
  adw_preferences_group_add (page_group (java, NULL), GTK_WIDGET (test));

  AdwPreferencesGroup *quick = ADW_PREFERENCES_GROUP (view->options[QUICK_PLAY]);
  view->server_radio = GTK_CHECK_BUTTON (gtk_check_button_new_with_label (C_ ("InstanceSettingsPage|", "Server address:")));
  view->world_radio = GTK_CHECK_BUTTON (gtk_check_button_new_with_label (C_ ("InstanceSettingsPage|", "Singleplayer world:")));
  gtk_check_button_set_group (view->world_radio, view->server_radio);
  adw_preferences_group_add (quick, GTK_WIDGET (view->server_radio));
  view->server = GTK_EDITABLE (page_entry (quick, C_ ("InstanceSettingsPage|", "Server address:"), "", FALSE));
  adw_preferences_group_add (quick, GTK_WIDGET (view->world_radio));
  view->worlds = GTK_DROP_DOWN (gtk_drop_down_new (NULL, NULL));
  gtk_accessible_update_relation (GTK_ACCESSIBLE (view->worlds), GTK_ACCESSIBLE_RELATION_LABELLED_BY, view->world_radio, NULL, -1);
  adw_preferences_group_add (quick, GTK_WIDGET (view->worlds));
  g_object_bind_property (view->server_radio, "active", view->server, "sensitive", G_BINDING_SYNC_CREATE);
  g_object_bind_property (view->world_radio, "active", view->worlds, "sensitive", G_BINDING_SYNC_CREATE);
  g_signal_connect_object (view->groups[JAVA_LOCATION], "notify::active", G_CALLBACK (group_changed), page, 0);
  g_signal_connect_object (view->fields[JAVA_PATH], "changed", G_CALLBACK (path_edited), page, 0);
  g_signal_connect (view->tabs, "notify::visible-child", G_CALLBACK (tab_changed), view);
  tab_changed (view->tabs, NULL, view);
  mesh_instance_settings_page_reload (page);
  return (MeshPageSpec){ .id = "settings", .title = C_ ("InstanceSettingsPage|", "Settings"), .help = "Instance-settings", .content = page, .should_display = visible, .apply = apply };
}
