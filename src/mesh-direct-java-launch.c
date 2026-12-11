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

#include "mesh-direct-java-launch.h"

#include "mesh-assets-utils.h"
#include "mesh-commandline.h"
#include "mesh-java-utils.h"
#include "mesh-launch-task.h"
#include "mesh-minecraft-instance.h"
#include "mesh-pre-launch-command.h"
#include "mesh-version-filter-data.h"

typedef struct
{
  MeshAuthSession *session;
  MeshQuickPlayTarget *target;
  MeshMinecraftLaunchPolicy policy;
} GameProcess;

static void
game_process_free (gpointer data)
{
  GameProcess *game = data;
  g_clear_object (&game->session);
  g_clear_object (&game->target);
  g_free (game);
}

static const gchar *const launch_policy_values[MESH_MINECRAFT_LAUNCH_POLICY_COUNT] = {
  [MESH_MINECRAFT_LAUNCH_AUTO] = "Auto",
  [MESH_MINECRAFT_LAUNCH_LAUNCHER_PART] = "LauncherPart",
  [MESH_MINECRAFT_LAUNCH_DIRECT] = "DirectJava",
};

const gchar *
mesh_minecraft_launch_policy_value (MeshMinecraftLaunchPolicy policy)
{
  g_return_val_if_fail (policy >= 0 && policy < MESH_MINECRAFT_LAUNCH_POLICY_COUNT, launch_policy_values[MESH_MINECRAFT_LAUNCH_AUTO]);
  return launch_policy_values[policy];
}

MeshMinecraftLaunchPolicy
mesh_minecraft_launch_policy_parse (const gchar *value, MeshMinecraftLaunchPolicy fallback)
{
  for (guint policy = 0; policy < MESH_MINECRAFT_LAUNCH_POLICY_COUNT; ++policy)
    if (g_strcmp0 (value, launch_policy_values[policy]) == 0)
      return (MeshMinecraftLaunchPolicy) policy;
  return fallback;
}

gboolean
mesh_minecraft_launch_policy_valid (const gchar *value)
{
  for (guint policy = 0; policy < MESH_MINECRAFT_LAUNCH_POLICY_COUNT; ++policy)
    if (g_strcmp0 (value, launch_policy_values[policy]) == 0)
      return TRUE;
  return FALSE;
}

MeshMinecraftLaunchMethod
mesh_minecraft_launch_method_resolve (MeshMinecraftLaunchPolicy policy, gboolean applet_era, gboolean has_main_class, gboolean has_applet_class, gboolean profiler_attached)
{
  if (policy == MESH_MINECRAFT_LAUNCH_LAUNCHER_PART)
    return MESH_MINECRAFT_LAUNCH_METHOD_LAUNCHER_PART;
  if (policy == MESH_MINECRAFT_LAUNCH_DIRECT)
    return MESH_MINECRAFT_LAUNCH_METHOD_DIRECT;
  if (applet_era || profiler_attached || (has_applet_class && !has_main_class))
    return MESH_MINECRAFT_LAUNCH_METHOD_LAUNCHER_PART;
  return MESH_MINECRAFT_LAUNCH_METHOD_DIRECT;
}

static void
report_launch_method (MeshLaunchStep *step, MeshMinecraftLaunchPolicy policy, MeshMinecraftLaunchMethod method, gboolean applet_era, gboolean profiler_attached)
{
  if (method == MESH_MINECRAFT_LAUNCH_METHOD_LAUNCHER_PART)
    {
      const gchar *reason = profiler_attached ? "a profiler is attached" : applet_era ? "this is an applet-era instance"
                                                                                      : "instance settings";
      g_autofree gchar *line = g_strdup_printf ("Launching Minecraft through the launcher part (%s).\n", reason);
      mesh_launch_step_log (step, MESH_LOG_LAUNCHER, line);
    }
  else
    mesh_launch_step_log (step, MESH_LOG_LAUNCHER, "Launching Minecraft directly.\n");
  if (policy == MESH_MINECRAFT_LAUNCH_DIRECT)
    {
      if (applet_era)
        mesh_launch_step_log (step, MESH_LOG_WARNING,
                              "The DirectJava launch method does not support applet-era instances; Minecraft may fail to start.\n");
      if (profiler_attached)
        mesh_launch_step_log (step, MESH_LOG_WARNING,
                              "The DirectJava launch method cannot hold the game for the profiler, so the profiler will not start.\n");
    }
}

static gchar *
replace_tokens (const gchar *text, GHashTable *tokens)
{
  g_autoptr (GString) result = g_string_new (NULL);
  const gchar *cursor = text;
  const gchar *start;
  while ((start = strstr (cursor, "${")))
    {
      const gchar *end = strchr (start + 2, '}');
      if (!end)
        break;
      g_string_append_len (result, cursor, start - cursor);
      g_autofree gchar *key = g_strndup (start + 2, end - start - 2);
      const gchar *value = g_hash_table_lookup (tokens, key);
      if (value)
        g_string_append (result, value);
      cursor = end + 1;
    }
  g_string_append (result, cursor);
  return g_string_free (g_steal_pointer (&result), FALSE);
}

static gboolean
uses_quick_play (MeshMinecraftInstance *instance)
{
  g_autoptr (MeshComponent) minecraft = mesh_pack_profile_lookup (mesh_minecraft_instance_profile (instance), "net.minecraft");
  MeshVersionFile *patch = minecraft ? mesh_component_patch (minecraft) : NULL;
  g_autoptr (GDateTime) released = patch ? mesh_version_file_time (patch, "releaseTime") : NULL;
  g_autoptr (GDateTime) threshold = mesh_minecraft_version_date (MESH_MINECRAFT_QUICK_PLAY);
  return released && g_date_time_compare (released, threshold) >= 0;
}

static GPtrArray *
game_arguments (MeshMinecraftInstance *instance, MeshLaunchProfile *profile, GameProcess *game, gboolean include_target)
{
  MeshInstance *base = MESH_INSTANCE (instance);
  const MeshAuthSessionData *auth = mesh_auth_session_data (game->session);
  g_autoptr (GPtrArray) args = g_ptr_array_new_with_free_func (g_free);
  const gchar *assets_root = mesh_minecraft_instance_path (instance, MESH_MINECRAFT_ASSETS);
  const gchar *id = mesh_mojang_asset_index_id (mesh_launch_profile_assets (profile));
  g_autoptr (MeshAssetsIndex) index = mesh_assets_index_read (assets_root, id, NULL);
  g_autofree gchar *assets_game = mesh_assets_game_path (index, assets_root, id,
                                                         mesh_minecraft_instance_path (instance, MESH_MINECRAFT_RESOURCES));
  g_autofree gchar *title = mesh_instance_name (base);
  g_autoptr (GHashTable) tokens = g_hash_table_new (g_str_hash, g_str_equal);
  const struct
  {
    const gchar *name;
    const gchar *value;
  } values[] = {
    { "auth_session", auth->session },
    { "auth_access_token", auth->access_token },
    { "auth_player_name", auth->player_name },
    { "auth_uuid", auth->uuid },
    { "user_properties", "{}" },
    { "user_type", auth->user_type },
    { "profile_name", title },
    { "version_name", mesh_launch_profile_string (profile, "version") },
    { "version_type", mesh_launch_profile_string (profile, "type") },
    { "game_directory", mesh_instance_path (base, MESH_INSTANCE_GAME_ROOT) },
    { "assets_root", assets_root },
    { "assets_index_name", id },
    { "game_assets", assets_game },
  };
  for (guint i = 0; i < G_N_ELEMENTS (values); ++i)
    if (values[i].value)
      g_hash_table_insert (tokens, (gpointer) values[i].name, (gpointer) values[i].value);
  g_auto (GStrv) raw = mesh_command_split (mesh_launch_profile_string (profile, "minecraftArguments"));
  for (guint i = 0; raw && raw[i]; ++i)
    g_ptr_array_add (args, replace_tokens (raw[i], tokens));
  const GPtrArray *tweakers = mesh_launch_profile_tweakers (profile);
  for (guint i = 0; i < tweakers->len; ++i)
    {
      g_ptr_array_add (args, g_strdup ("--tweakClass"));
      g_ptr_array_add (args, g_strdup (tweakers->pdata[i]));
    }
  if (include_target && game->target)
    {
      const gchar *address = mesh_quick_play_address (game->target);
      const gchar *world = mesh_quick_play_world (game->target);
      guint16 port = mesh_quick_play_port (game->target);
      if (address && *address && uses_quick_play (instance))
        {
          g_ptr_array_add (args, g_strdup ("--quickPlayMultiplayer"));
          g_ptr_array_add (args, strchr (address, ':') && address[0] != '[' ? g_strdup_printf ("[%s]:%u", address, port) : g_strdup_printf ("%s:%u", address, port));
        }
      else if (address && *address)
        {
          g_ptr_array_add (args, g_strdup ("--server"));
          g_ptr_array_add (args, g_strdup (address));
          g_ptr_array_add (args, g_strdup ("--port"));
          g_ptr_array_add (args, g_strdup_printf ("%u", port));
        }
      if (world && *world)
        {
          g_ptr_array_add (args, g_strdup ("--quickPlaySingleplayer"));
          g_ptr_array_add (args, g_strdup (world));
        }
    }
  if (auth->demo)
    g_ptr_array_add (args, g_strdup ("--demo"));
  if (include_target && !mesh_instance_setting_boolean (base, "LaunchMaximized"))
    {
      const gchar *const keys[] = { "MinecraftWinWidth", "MinecraftWinHeight" };
      const gchar *const flags[] = { "--width", "--height" };
      for (guint i = 0; i < G_N_ELEMENTS (keys); ++i)
        if (!g_ptr_array_find_with_equal_func (args, flags[i], g_str_equal, NULL))
          {
            g_ptr_array_add (args, g_strdup (flags[i]));
            gint size = mesh_minecraft_window_dimension (mesh_instance_setting_integer (base, keys[i]), i == 0);
            g_ptr_array_add (args, g_strdup_printf ("%d", size));
          }
    }
  return g_steal_pointer (&args);
}

static void
script_field (GString *script, const gchar *key, const gchar *value)
{
  if (!value || !*value)
    return;
  g_string_append_printf (script, "%s ", key);
  for (const gchar *p = value; *p; ++p)
    g_string_append_c (script, *p == '\r' || *p == '\n' ? ' ' : *p);
  g_string_append_c (script, '\n');
}

static GBytes *
launch_script (MeshMinecraftInstance *instance, MeshLaunchProfile *profile, GameProcess *game, const GPtrArray *classpath, const GPtrArray *natives, const gchar *native_directory)
{
  g_autoptr (GString) script = g_string_new (NULL);
  const MeshAuthSessionData *auth = mesh_auth_session_data (game->session);
  MeshInstance *base = MESH_INSTANCE (instance);
  script_field (script, "mainClass", mesh_launch_profile_string (profile, "mainClass"));
  script_field (script, "appletClass", mesh_launch_profile_string (profile, "appletClass"));
  if (game->target)
    {
      script_field (script, "joinWorld", mesh_quick_play_world (game->target));
      const gchar *address = mesh_quick_play_address (game->target);
      if (address && *address)
        {
          g_autofree gchar *port = g_strdup_printf ("%u", mesh_quick_play_port (game->target));
          script_field (script, "serverAddress", address);
          script_field (script, "serverPort", port);
          script_field (script, "useQuickPlay", uses_quick_play (instance) ? "1" : "0");
        }
    }
  g_autoptr (GPtrArray) arguments = game_arguments (instance, profile, game, FALSE);
  for (guint i = 0; i < arguments->len; ++i)
    script_field (script, "param", arguments->pdata[i]);
  g_autofree gchar *title = mesh_instance_window_title (base, "MeshMC");
  g_autofree gchar *name = mesh_instance_display_title (base);
  g_autofree gchar *icon = mesh_instance_icon (base);
  gint width = mesh_minecraft_window_dimension (mesh_instance_setting_integer (base, "MinecraftWinWidth"), TRUE);
  gint height = mesh_minecraft_window_dimension (mesh_instance_setting_integer (base, "MinecraftWinHeight"), FALSE);
  g_autofree gchar *size = mesh_instance_setting_boolean (base, "LaunchMaximized") ? g_strdup ("max") : g_strdup_printf ("%dx%d", width, height);
  script_field (script, "windowTitle", title);
  script_field (script, "windowParams", size);
  script_field (script, "instanceTitle", name);
  script_field (script, "instanceIconId", icon);
  script_field (script, "userName", auth->player_name);
  script_field (script, "sessionId", auth->session);
  for (guint i = 0; i < classpath->len; ++i)
    script_field (script, "cp", classpath->pdata[i]);
  for (guint i = 0; i < natives->len; ++i)
    script_field (script, "ext", natives->pdata[i]);
  script_field (script, "natives", native_directory);
  g_auto (GStrv) traits = mesh_launch_profile_traits (profile);
  for (guint i = 0; traits[i]; ++i)
    script_field (script, "traits", traits[i]);
  script_field (script, "launcher", "onesix");
  return g_string_free_to_bytes (g_steal_pointer (&script));
}

static gboolean
prepare (MeshLaunchStep *step, gpointer data, GStrv *argv, gchar **working_directory, GBytes **initial_input, GBytes **activation_input, GError **error)
{
  GameProcess *game = data;
  MeshLaunchTask *owner = mesh_launch_step_owner (step);
  MeshInstance *base = mesh_launch_task_instance (owner);
  MeshMinecraftInstance *instance = MESH_MINECRAFT_INSTANCE (base);
  g_autoptr (MeshLaunchProfile) profile = mesh_minecraft_instance_build_profile (instance, error);
  if (!profile)
    return FALSE;
  const gchar *main_class = mesh_launch_profile_string (profile, "mainClass");
  const gchar *applet_class = mesh_launch_profile_string (profile, "appletClass");
  const gboolean applet_era = mesh_launch_profile_has_trait (profile, "legacyLaunch") ||
                              mesh_launch_profile_has_trait (profile, "alphaLaunch");
  const gboolean profiler_attached = mesh_launch_task_has_profiler (owner);
  const MeshMinecraftLaunchMethod method =
      mesh_minecraft_launch_method_resolve (game->policy, applet_era, *main_class, *applet_class, profiler_attached);
  report_launch_method (step, game->policy, method, applet_era, profiler_attached);
  if (!*main_class && (method == MESH_MINECRAFT_LAUNCH_METHOD_DIRECT || !*applet_class))
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA,
                           method == MESH_MINECRAFT_LAUNCH_METHOD_DIRECT && *applet_class
                               ? "This applet-era instance has no main class, so the DirectJava launch method cannot start it. Use Auto or the launcher part."
                               : "Minecraft has no launch class");
      return FALSE;
    }
  g_autofree gchar *configured = mesh_instance_setting_string (base, "JavaPath", "");
  g_autofree gchar *java = mesh_fs_resolve_executable (configured);
  if (!java)
    {
      g_set_error (error, G_IO_ERROR, G_IO_ERROR_NOT_FOUND, "Java executable was not found: %s", configured);
      return FALSE;
    }
  g_autoptr (GPtrArray) args = g_ptr_array_new_with_free_func (g_free);
  g_autofree gchar *wrapper = mesh_instance_setting_string (base, "WrapperCommand", "");
  g_auto (GStrv) wrapper_args = mesh_command_split (wrapper);
  if (wrapper_args && wrapper_args[0])
    {
      g_autofree gchar *wrapper_path = mesh_fs_resolve_executable (wrapper_args[0]);
      if (!wrapper_path)
        {
          g_set_error (error, G_IO_ERROR, G_IO_ERROR_NOT_FOUND, "Wrapper command was not found: %s", wrapper_args[0]);
          return FALSE;
        }
      g_ptr_array_add (args, g_steal_pointer (&wrapper_path));
      for (guint i = 1; wrapper_args[i]; ++i)
        g_ptr_array_add (args, g_strdup (wrapper_args[i]));
    }
  g_ptr_array_add (args, g_steal_pointer (&java));
  g_auto (GStrv) vm = mesh_minecraft_instance_java_arguments (instance);
  for (guint i = 0; vm[i]; ++i)
    g_ptr_array_add (args, g_strdup (vm[i]));
  const gchar *natives = mesh_launch_task_native_directory (owner);
  if (!natives)
    natives = mesh_minecraft_instance_path (instance, MESH_MINECRAFT_NATIVES);
  g_ptr_array_add (args, g_strconcat ("-Djava.library.path=", natives, NULL));
  if (method == MESH_MINECRAFT_LAUNCH_METHOD_DIRECT)
    {
      /* The launcher part sets these properties in process; keep parity for the CraftPresence mod. */
      g_autofree gchar *title = mesh_instance_display_title (base);
      g_autofree gchar *icon = mesh_instance_icon (base);
      g_ptr_array_add (args, g_strconcat ("-Dmultimc.instance.title=", title, NULL));
      g_ptr_array_add (args, g_strconcat ("-Dmultimc.instance.icon=", icon, NULL));
    }

  g_autoptr (GPtrArray) jars = g_ptr_array_new_with_free_func (g_free);
  g_autoptr (GPtrArray) native_jars = g_ptr_array_new_with_free_func (g_free);
  mesh_launch_profile_collect_classpath (profile, mesh_minecraft_instance_java_bits (instance),
                                         mesh_minecraft_instance_path (instance, MESH_MINECRAFT_SHARED_LIBRARIES),
                                         mesh_minecraft_instance_path (instance, MESH_MINECRAFT_LOCAL_LIBRARIES),
                                         mesh_minecraft_instance_path (instance, MESH_MINECRAFT_BIN), jars, native_jars);
  if (!jars->len)
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "Minecraft classpath is empty");
      return FALSE;
    }
  for (guint i = 0; i < jars->len; ++i)
    if (!g_file_test (jars->pdata[i], G_FILE_TEST_IS_REGULAR))
      {
        g_set_error (error, G_IO_ERROR, G_IO_ERROR_NOT_FOUND, "Required Minecraft JAR is missing: %s", (gchar *) jars->pdata[i]);
        return FALSE;
      }

  if (method == MESH_MINECRAFT_LAUNCH_METHOD_LAUNCHER_PART)
    {
      g_autofree gchar *launcher = mesh_java_find_launch_jar (".", "MeshLaunch.jar");
      if (!launcher)
        {
          g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_NOT_FOUND, "Minecraft launcher JAR (MeshLaunch.jar) was not found");
          return FALSE;
        }
      *initial_input = launch_script (instance, profile, game, jars, native_jars, natives);
      *activation_input = g_bytes_new_static ("launch\n", 7);
      g_ptr_array_insert (jars, 0, g_steal_pointer (&launcher));
    }

  g_ptr_array_add (jars, NULL);
  g_ptr_array_add (args, g_strdup ("-cp"));
  g_ptr_array_add (args, g_strjoinv (G_SEARCHPATH_SEPARATOR_S, (GStrv) jars->pdata));
  g_ptr_array_add (args, g_strdup (method == MESH_MINECRAFT_LAUNCH_METHOD_LAUNCHER_PART ? "org.gnome.gitlab.msduman.meshmc.EntryPoint" : main_class));
  if (method == MESH_MINECRAFT_LAUNCH_METHOD_DIRECT)
    {
      g_autoptr (GPtrArray) minecraft = game_arguments (instance, profile, game, TRUE);
      g_ptr_array_extend_and_steal (args, g_steal_pointer (&minecraft));
    }
  g_ptr_array_add (args, NULL);
  *argv = (GStrv) g_ptr_array_free (g_steal_pointer (&args), FALSE);
  *working_directory = g_strdup (mesh_instance_path (base, MESH_INSTANCE_GAME_ROOT));
  return TRUE;
}

MeshLaunchStep *
mesh_minecraft_process_step_new (MeshAuthSession *session, MeshQuickPlayTarget *target, MeshMinecraftLaunchPolicy policy)
{
  GameProcess *game = g_new0 (GameProcess, 1);
  game->session = g_object_ref (session);
  game->target = target ? g_object_ref (target) : NULL;
  game->policy = policy;
  return mesh_launch_game_process_deferred_new (prepare, game, game_process_free);
}
