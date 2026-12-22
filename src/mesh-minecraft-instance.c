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

#include "mesh-minecraft-instance.h"

#include "mesh-check-java.h"
#include "mesh-claim-account.h"
#include "mesh-commandline.h"
#include "mesh-config.h"
#include "mesh-create-game-folders.h"
#include "mesh-datapack-folder-model.h"
#include "mesh-direct-java-launch.h"
#include "mesh-extract-natives.h"
#include "mesh-ini-settings-object.h"
#include "mesh-java-utils.h"
#include "mesh-java-version.h"
#include "mesh-launch-task.h"
#include "mesh-legacy-instance.h"
#include "mesh-lookup-server-address.h"
#include "mesh-minecraft-load-and-check.h"
#include "mesh-minecraft-update.h"
#include "mesh-mod-minecraft-jar.h"
#include "mesh-multi-matcher.h"
#include "mesh-post-launch-command.h"
#include "mesh-pre-launch-command.h"
#include "mesh-print-instance-info.h"
#include "mesh-reconstruct-assets.h"
#include "mesh-regexp-matcher.h"
#include "mesh-resourcepack-folder-model.h"
#include "mesh-scan-mod-folders.h"
#include "mesh-text-print.h"
#include "mesh-texturepack-folder-model.h"
#include "mesh-update.h"
#include "mesh-version-compare.h"

typedef struct
{
  gchar *root;
  MeshMetaIndex *index;
#ifdef MESH_MINECRAFT_HTTP
  SoupSession *session;
  MeshHttpCache *cache;
#endif
} MinecraftServices;

struct _MeshMinecraftInstance
{
  MeshInstance parent_instance;
  MeshSettings *settings;
  MeshSettings *global;
  MeshPackProfile *profile;
  MeshWorldList *worlds;
  MeshGameOptions *options;
  gchar *game;
  gchar *mods;
  gchar *config;
  gchar *paths[MESH_MINECRAFT_PATH_COUNT];
  MeshModFolder *mod_folders[MESH_MINECRAFT_PATH_COUNT];
#ifdef MESH_MINECRAFT_HTTP
  SoupSession *session;
  MeshHttpCache *cache;
#endif
};

G_DEFINE_FINAL_TYPE (MeshMinecraftInstance, mesh_minecraft_instance, MESH_TYPE_INSTANCE)

static void
services_free (gpointer data)
{
  MinecraftServices *services = data;
  g_free (services->root);
  g_clear_object (&services->index);
#ifdef MESH_MINECRAFT_HTTP
  g_clear_object (&services->session);
  g_clear_object (&services->cache);
#endif
  g_free (services);
}

static void
finalize (GObject *object)
{
  MeshMinecraftInstance *self = MESH_MINECRAFT_INSTANCE (object);
  g_clear_object (&self->settings);
  g_clear_object (&self->global);
  g_clear_object (&self->profile);
  g_clear_object (&self->worlds);
  g_clear_object (&self->options);
#ifdef MESH_MINECRAFT_HTTP
  g_clear_object (&self->session);
  g_clear_object (&self->cache);
#endif
  g_free (self->game);
  g_free (self->mods);
  g_free (self->config);
  for (guint i = 0; i < G_N_ELEMENTS (self->paths); ++i)
    {
      g_free (self->paths[i]);
      g_clear_object (&self->mod_folders[i]);
    }
  G_OBJECT_CLASS (mesh_minecraft_instance_parent_class)->finalize (object);
}

static const gchar *
instance_path (MeshInstance *instance, MeshInstancePath path)
{
  MeshMinecraftInstance *self = MESH_MINECRAFT_INSTANCE (instance);
  switch (path)
    {
    case MESH_INSTANCE_GAME_ROOT:
    case MESH_INSTANCE_LOG_ROOT:
      return self->game;
    case MESH_INSTANCE_MODS_ROOT:
      return self->mods;
    case MESH_INSTANCE_CONFIG_ROOT:
      return self->config;
    default:
      return NULL;
    }
}

const gchar *
mesh_minecraft_instance_path (MeshMinecraftInstance *instance, MeshMinecraftPath path)
{
  return (guint) path < G_N_ELEMENTS (instance->paths) ? instance->paths[path] : NULL;
}

MeshPackProfile *
mesh_minecraft_instance_profile (MeshMinecraftInstance *instance)
{
  return instance->profile;
}

gchar *
mesh_minecraft_instance_java_directory (MeshMinecraftInstance *instance)
{
  if (instance->global)
    return mesh_java_managed_root (instance->global);
  g_autofree gchar *root = g_path_get_dirname (instance->paths[MESH_MINECRAFT_SHARED_LIBRARIES]);
  return g_build_filename (root, "java", NULL);
}

gchar *
mesh_minecraft_instance_default_java (MeshMinecraftInstance *instance)
{
  g_autoptr (GVariant) path = instance->global ? mesh_settings_get (instance->global, "JavaPath") : NULL;
  return path ? g_variant_dup_string (path, NULL) : NULL;
}

MeshOpSys
mesh_minecraft_instance_rule_system (MeshMinecraftInstance *instance)
{
  const MeshJavaCheckResult *java = mesh_launch_task_java (mesh_instance_launch_task (MESH_INSTANCE (instance)));
  g_autofree gchar *configured = java ? NULL : mesh_instance_setting_string (MESH_INSTANCE (instance), "JavaArchitecture", "");
  const gchar *architecture = java ? java->architecture : configured;
  return mesh_os_library_system (architecture);
}

guint
mesh_minecraft_instance_java_bits (MeshMinecraftInstance *instance)
{
  const MeshJavaCheckResult *java = mesh_launch_task_java (mesh_instance_launch_task (MESH_INSTANCE (instance)));
  g_autofree gchar *configured = java ? NULL : mesh_instance_setting_string (MESH_INSTANCE (instance), "JavaArchitecture", "");
  const gchar *architecture = java ? java->architecture : configured;
  switch (mesh_architecture_from_string (architecture))
    {
    case MESH_ARCH_X86:
    case MESH_ARCH_ARM32:
      return 32;
    case MESH_ARCH_UNKNOWN:
      return sizeof (void *) * 8;
    default:
      return 64;
    }
}

MeshLaunchProfile *
mesh_minecraft_instance_build_profile (MeshMinecraftInstance *instance, GError **error)
{
  return mesh_pack_profile_build_launch (instance->profile, mesh_minecraft_instance_rule_system (instance), error);
}

MeshWorldList *
mesh_minecraft_instance_worlds (MeshMinecraftInstance *instance, GError **error)
{
  if (!instance->worlds)
    instance->worlds = mesh_world_list_new (instance->paths[MESH_MINECRAFT_SAVES], error);
  return instance->worlds;
}

static void
running_changed (MeshInstance *instance, gboolean running, MeshModFolder *folder)
{
  (void) instance;
  mesh_mod_folder_set_read_only (folder, running);
}

MeshModFolder *
mesh_minecraft_instance_mods (MeshMinecraftInstance *instance, MeshMinecraftPath kind)
{
  g_return_val_if_fail ((guint) kind < G_N_ELEMENTS (instance->mod_folders), NULL);
  MeshInstance *base = MESH_INSTANCE (instance);
  g_autofree gchar *data_directory = NULL;
  if (kind == MESH_MINECRAFT_DATA_PACKS)
    {
      if (!mesh_instance_setting_boolean (base, "GlobalDataPacksEnabled"))
        {
          g_clear_object (&instance->mod_folders[kind]);
          return NULL;
        }
      g_autofree gchar *configured = mesh_instance_setting_string (base, "GlobalDataPacksPath", "");
      g_strstrip (configured);
      data_directory = mesh_fs_path_inside (instance->game, *configured ? configured : "datapacks");
      if (!data_directory || g_str_equal (instance->game, data_directory))
        {
          g_clear_object (&instance->mod_folders[kind]);
          return NULL;
        }
      if (instance->mod_folders[kind] &&
          g_strcmp0 (data_directory, mesh_mod_folder_directory (instance->mod_folders[kind])) != 0)
        g_clear_object (&instance->mod_folders[kind]);
    }

  if (instance->mod_folders[kind])
    return instance->mod_folders[kind];

  const gchar *directory = instance->paths[kind];
  MeshModFolder *folder;
  switch (kind)
    {
    case MESH_MINECRAFT_MODS:
    case MESH_MINECRAFT_CORE_MODS:
      folder = mesh_mod_folder_new (directory, MESH_MOD_FOLDER_MODS);
      break;
    case MESH_MINECRAFT_RESOURCE_PACKS:
      folder = mesh_resource_pack_folder_new (directory);
      break;
    case MESH_MINECRAFT_TEXTURE_PACKS:
      folder = mesh_texture_pack_folder_new (directory);
      break;
    case MESH_MINECRAFT_SHADER_PACKS:
      folder = mesh_mod_folder_new (directory, MESH_MOD_FOLDER_SHADERS);
      break;
    case MESH_MINECRAFT_DATA_PACKS:
      folder = mesh_datapack_folder_new (data_directory);
      break;
    default:
      return NULL;
    }
  mesh_mod_folder_set_read_only (folder, mesh_instance_is_running (base));
  g_signal_connect_object (base, "running-status-changed", G_CALLBACK (running_changed), folder, 0);
  instance->mod_folders[kind] = folder;
  return folder;
}

MeshGameOptions *
mesh_minecraft_instance_options (MeshMinecraftInstance *instance)
{
  if (!instance->options)
    {
      g_autofree gchar *path = g_build_filename (instance->game, "options.txt", NULL);
      instance->options = mesh_game_options_new (path);
    }
  return instance->options;
}

#ifdef MESH_MINECRAFT_HTTP
SoupSession *
mesh_minecraft_instance_session (MeshMinecraftInstance *instance)
{
  return instance->session;
}

MeshHttpCache *
mesh_minecraft_instance_cache (MeshMinecraftInstance *instance)
{
  return instance->cache;
}
#endif

gboolean
mesh_minecraft_instance_supports_demo (MeshMinecraftInstance *instance)
{
  g_autoptr (MeshComponent) component = mesh_pack_profile_lookup (instance->profile, "net.minecraft");
  g_autofree gchar *legacy = component ? NULL : mesh_instance_setting_string (MESH_INSTANCE (instance), "IntendedVersion", "");
  const gchar *version = component ? mesh_component_version (component) : legacy;
  if (strlen (version) == 6 && g_ascii_isdigit (version[0]) && g_ascii_isdigit (version[1]) &&
      version[2] == 'w' && g_ascii_isdigit (version[3]) && g_ascii_isdigit (version[4]) && g_ascii_islower (version[5]))
    {
      guint number = (version[0] - '0') * 1000 + (version[1] - '0') * 100 + (version[3] - '0') * 10 + version[4] - '0';
      return number >= 1216;
    }
  return *version && mesh_version_compare (version, "1.3.1") >= 0;
}

gint
mesh_minecraft_window_dimension (gint64 value, gboolean width)
{
  if (value < MESH_GAME_WINDOW_MIN_SIZE || value > MESH_GAME_WINDOW_MAX_SIZE)
    return width ? 854 : 480;
  return (gint) value;
}

gchar **
mesh_minecraft_instance_java_arguments (MeshMinecraftInstance *instance)
{
  MeshInstance *base = MESH_INSTANCE (instance);
  g_auto (GStrv) custom = mesh_instance_extra_arguments (base);
  g_autoptr (GPtrArray) args = g_ptr_array_new_with_free_func (g_free);
  gboolean custom_shadow_pages = FALSE;
  for (guint i = 0; custom && custom[i]; ++i)
    {
      g_ptr_array_add (args, g_strdup (custom[i]));
      if (g_str_has_prefix (custom[i], "-XX:StackShadowPages="))
        custom_shadow_pages = TRUE;
    }

  g_autoptr (MeshLaunchProfile) profile = mesh_minecraft_instance_build_profile (instance, NULL);
  const GPtrArray *jar_mods = profile ? mesh_launch_profile_libraries (profile, MESH_VERSION_JAR_MODS) : NULL;
  if (jar_mods && jar_mods->len)
    {
      g_ptr_array_add (args, g_strdup ("-Dfml.ignoreInvalidMinecraftCertificates=true"));
      g_ptr_array_add (args, g_strdup ("-Dfml.ignorePatchDiscrepancies=true"));
    }
#ifdef __APPLE__
  g_autofree gchar *title = mesh_instance_window_title (base, "MeshMC");
  g_ptr_array_add (args, g_strdup ("-Xdock:icon=icon.png"));
  g_ptr_array_add (args, g_strconcat ("-Xdock:name=", title, NULL));
  if (profile && mesh_launch_profile_has_trait (profile, "FirstThreadOnMacOS"))
    g_ptr_array_add (args, g_strdup ("-XstartOnFirstThread"));
#endif
  if (profile && !custom_shadow_pages)
    {
      g_auto (GStrv) traits = mesh_launch_profile_traits (profile);
      gint64 pages = 0;
      const gchar *prefix = "StackShadowPages=";
      for (guint i = 0; traits && traits[i]; ++i)
        if (g_str_has_prefix (traits[i], prefix))
          {
            gint64 value;
            if (g_ascii_string_to_signed (traits[i] + strlen (prefix), 10, 1, G_MAXINT, &value, NULL))
              pages = value;
          }
      if (pages > 0)
        g_ptr_array_add (args, g_strdup_printf ("-XX:StackShadowPages=%" G_GINT64_FORMAT, pages));
    }
  gint64 min = mesh_instance_setting_integer (base, "MinMemAlloc");
  gint64 max = mesh_instance_setting_integer (base, "MaxMemAlloc");
  if (min > 0 && max > 0)
    {
      g_ptr_array_add (args, g_strdup_printf ("-Xms%" G_GINT64_FORMAT "m", MIN (min, max)));
      g_ptr_array_add (args, g_strdup_printf ("-Xmx%" G_GINT64_FORMAT "m", MAX (min, max)));
    }
  const MeshJavaCheckResult *java = mesh_launch_task_java (mesh_instance_launch_task (base));
  g_autofree gchar *version_text = java ? NULL : mesh_instance_setting_string (base, "JavaVersion", "");
  g_auto (MeshJavaVersion) fallback = java ? (MeshJavaVersion){ 0 } : mesh_java_version_parse (version_text);
  const MeshJavaVersion *version = java ? &java->version : &fallback;
  gint64 permgen = mesh_instance_setting_integer (base, "PermGen");
  if (version->parseable && mesh_java_version_requires_permgen (version) && permgen > 0 && permgen != 64)
    g_ptr_array_add (args, g_strdup_printf ("-XX:PermSize=%" G_GINT64_FORMAT "m", permgen));
  if (version->major >= 9)
    g_ptr_array_add (args, g_strdup ("-XX:-UseBASE64Intrinsics"));
  g_ptr_array_add (args, g_strdup ("-Duser.language=en"));
  g_ptr_array_add (args, NULL);
  return (GStrv) g_ptr_array_free (g_steal_pointer (&args), FALSE);
}

static GHashTable *
variables (MeshInstance *instance)
{
  MeshMinecraftInstance *self = MESH_MINECRAFT_INSTANCE (instance);
  GHashTable *values = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, g_free);
  g_hash_table_insert (values, g_strdup ("INST_NAME"), mesh_instance_name (instance));
  g_hash_table_insert (values, g_strdup ("INST_ID"), g_strdup (mesh_instance_id (instance)));
  g_hash_table_insert (values, g_strdup ("INST_DIR"), g_strdup (mesh_instance_root (instance)));
  g_hash_table_insert (values, g_strdup ("INST_MC_DIR"), g_strdup (self->game));
  const MeshJavaCheckResult *java = mesh_launch_task_java (mesh_instance_launch_task (instance));
  g_hash_table_insert (values, g_strdup ("INST_JAVA"), java ? g_strdup (java->path) : mesh_instance_setting_string (instance, "JavaPath", ""));
  g_auto (GStrv) args = mesh_minecraft_instance_java_arguments (self);
  g_hash_table_insert (values, g_strdup ("INST_JAVA_ARGS"), g_strjoinv (" ", args));
  return values;
}

static gchar **
environment (MeshInstance *instance)
{
  gchar **environment = mesh_java_clean_environment (NULL);
  g_autoptr (GHashTable) values = variables (instance);
  GHashTableIter it;
  gpointer key, value;
  g_hash_table_iter_init (&it, values);
  while (g_hash_table_iter_next (&it, &key, &value))
    environment = g_environ_setenv (environment, key, value, TRUE);
  return environment;
}

static gchar **
traits (MeshInstance *instance)
{
  g_autoptr (MeshLaunchProfile) profile = mesh_minecraft_instance_build_profile (MESH_MINECRAFT_INSTANCE (instance), NULL);
  if (profile)
    return mesh_launch_profile_traits (profile);
  gchar **missing = g_new0 (gchar *, 2);
  missing[0] = g_strdup ("version-incomplete");
  return missing;
}

static gboolean
is_minecraft_log (MeshInstance *instance, const gchar *relative)
{
  (void) instance;
  static MeshPathMatcher *matcher;
  if (g_once_init_enter_pointer (&matcher))
    {
      g_autoptr (MeshPathMatcher) log = mesh_regexp_matcher_new ("[.]log(?:[.][0-9]*)?(?:[.]gz)?$", TRUE, NULL);
      g_autoptr (MeshPathMatcher) crash = mesh_regexp_matcher_new ("crash-.*[.]txt$", TRUE, NULL);
      g_autoptr (MeshPathMatcher) idmap = mesh_regexp_matcher_new ("IDMap dump.*[.]txt$", TRUE, NULL);
      g_autoptr (MeshPathMatcher) modloader = mesh_regexp_matcher_new ("ModLoader[.]txt(?:[.].*)?$", TRUE, NULL);
      MeshPathMatcher *children[] = { log, crash, idmap, modloader };
      g_once_init_leave_pointer (&matcher, mesh_multi_matcher_new (children, G_N_ELEMENTS (children)));
    }
  return mesh_path_matcher_matches (matcher, relative);
}

static MeshLogLevel
guess_level (MeshInstance *instance, const gchar *line, MeshLogLevel fallback)
{
  (void) instance;
  if (strstr (line, "overwriting existing"))
    return MESH_LOG_FATAL;
  static gsize initialized;
  static GRegex *format;
  static GRegex *exception;
  if (g_once_init_enter (&initialized))
    {
      format = g_regex_new ("\\[[0-9:]+\\] \\[[^/]+/([^]]+)\\]", G_REGEX_OPTIMIZE, 0, NULL);
      exception = g_regex_new ("(?:Exception in thread|\\s+at (?:[A-Za-z_$][A-Za-z0-9_$]*[.])+[A-Za-z_$]|"
                               "Caused by: (?:[A-Za-z_$][A-Za-z0-9_$]*[.])+[A-Za-z_$]|"
                               "(?:[A-Za-z_$][A-Za-z0-9_$]*[.])+[A-Za-z0-9_$]*(?:Exception|Error|Throwable)|"
                               "[.]{3} [0-9]+ more$)",
                               G_REGEX_OPTIMIZE, 0, NULL);
      g_once_init_leave (&initialized, 1);
    }
  if (g_regex_match (exception, line, 0, NULL))
    return MESH_LOG_ERROR;

  g_autoptr (GMatchInfo) match = NULL;
  if (g_regex_match (format, line, 0, &match))
    {
      g_autofree gchar *level = g_match_info_fetch (match, 1);
      if (g_str_equal (level, "INFO"))
        return MESH_LOG_MESSAGE;
      if (g_str_equal (level, "WARN"))
        return MESH_LOG_WARNING;
      if (g_str_equal (level, "ERROR"))
        return MESH_LOG_ERROR;
      if (g_str_equal (level, "FATAL"))
        return MESH_LOG_FATAL;
      if (g_str_equal (level, "TRACE") || g_str_equal (level, "DEBUG"))
        return MESH_LOG_DEBUG;
      return fallback;
    }
  if (strstr (line, "[DEBUG]"))
    return MESH_LOG_DEBUG;
  if (strstr (line, "[WARNING]"))
    return MESH_LOG_WARNING;
  if (strstr (line, "[SEVERE]") || strstr (line, "[STDERR]"))
    return MESH_LOG_ERROR;
  if (strstr (line, "[INFO]") || strstr (line, "[CONFIG]") || strstr (line, "[FINE]") ||
      strstr (line, "[FINER]") || strstr (line, "[FINEST]"))
    return MESH_LOG_MESSAGE;
  return fallback;
}

static gboolean
can_edit (MeshInstance *instance)
{
  (void) instance;
  return TRUE;
}

static gboolean
can_launch (MeshInstance *instance)
{
  MeshMinecraftInstance *self = MESH_MINECRAFT_INSTANCE (instance);
  g_autoptr (MeshComponent) minecraft = mesh_pack_profile_lookup (self->profile, "net.minecraft");
  return minecraft && mesh_component_enabled (minecraft) && !mesh_instance_has_broken_version (instance);
}

static const gchar *
description (MeshInstance *instance)
{
  (void) instance;
  return "Minecraft";
}

static MeshTask *
create_update (MeshInstance *instance, gboolean online)
{
  MeshMinecraftInstance *self = MESH_MINECRAFT_INSTANCE (instance);
  return online ? mesh_minecraft_update_new (self, TRUE) : mesh_minecraft_load_and_check_new (self);
}

static void
append_step (MeshLaunchTask *launch, MeshLaunchStep *step)
{
  mesh_launch_task_append (launch, step);
  g_object_unref (step);
}

static MeshQuickPlayTarget *
configured_target (MeshInstance *instance)
{
  if (!mesh_instance_setting_boolean (instance, "JoinWorldOnLaunch"))
    return NULL;
  if (mesh_instance_setting_boolean (instance, "JoinServerOnLaunch"))
    {
      g_autofree gchar *address = mesh_instance_setting_string (instance, "JoinServerOnLaunchAddress", "");
      return *address ? mesh_quick_play_multiplayer (address) : NULL;
    }
  if (mesh_instance_setting_boolean (instance, "JoinSingleplayerWorldOnLaunch"))
    {
      g_autofree gchar *name = mesh_instance_setting_string (instance, "JoinSingleplayerWorldOnLaunchName", "");
      return *name ? mesh_quick_play_singleplayer (name) : NULL;
    }
  return NULL;
}

static MeshLaunchTask *
create_launch (MeshInstance *instance, GObject *auth, MeshQuickPlayTarget *target)
{
  if (!MESH_IS_AUTH_SESSION (auth))
    return NULL;
  MeshAuthSession *session = MESH_AUTH_SESSION (auth);
  const MeshAuthSessionData *account = mesh_auth_session_data (session);
  if (account->status != MESH_AUTH_PLAYABLE_OFFLINE && account->status != MESH_AUTH_PLAYABLE_ONLINE)
    return NULL;
  MeshMinecraftInstance *self = MESH_MINECRAFT_INSTANCE (instance);
  MeshLaunchTask *launch = mesh_launch_task_new (instance);
  g_autoptr (GHashTable) censor = mesh_auth_session_censor (session);
  mesh_launch_task_set_censor (launch, censor);
  g_autofree gchar *header = g_strdup_printf ("Minecraft folder is:\n%s\n", self->game);
  append_step (launch, mesh_launch_text_line_step_new (header, MESH_LOG_LAUNCHER));
  g_autofree gchar *configured = mesh_instance_setting_string (instance, "MCLaunchMethod", mesh_minecraft_launch_policy_value (MESH_MINECRAFT_LAUNCH_LAUNCHER_PART));
  if (!mesh_minecraft_launch_policy_valid (configured))
    {
      g_autofree gchar *invalid = g_strdup_printf ("Selected launch method \"%s\" is not valid.\n\n", configured);
      append_step (launch, mesh_launch_text_line_step_new (invalid, MESH_LOG_FATAL));
      return launch;
    }
  const MeshMinecraftLaunchPolicy policy = mesh_minecraft_launch_policy_parse (configured, MESH_MINECRAFT_LAUNCH_LAUNCHER_PART);
  MeshNetMode mode = account->status == MESH_AUTH_PLAYABLE_ONLINE ? MESH_NET_ONLINE : MESH_NET_OFFLINE;
  g_autofree gchar *jar = mesh_java_find_checker_jar (".");
  append_step (launch, mesh_launch_select_java_new (jar, NULL, mode));
  append_step (launch, mesh_create_game_folders_step_new ());
  g_autoptr (MeshQuickPlayTarget) fallback = NULL;
  if (account->demo)
    target = NULL;
  else if (!target)
    target = fallback = configured_target (instance);
  if (target && mesh_quick_play_address (target) && mesh_quick_play_port (target) == MESH_MINECRAFT_DEFAULT_PORT)
    append_step (launch, mesh_launch_server_lookup_new (target));
  g_autofree gchar *pre = mesh_instance_setting_string (instance, "PreLaunchCommand", "");
  if (*pre)
    append_step (launch, mesh_launch_pre_command_new (self->game));
  if (account->status == MESH_AUTH_PLAYABLE_ONLINE && !account->demo)
    append_step (launch, mesh_claim_account_step_new (session));
  append_step (launch, mesh_launch_update_step_new (mode));
  append_step (launch, mesh_mod_minecraft_jar_step_new ());
  append_step (launch, mesh_scan_mod_folders_step_new ());
  append_step (launch, mesh_extract_natives_step_new ());
  append_step (launch, mesh_print_instance_info_step_new ());
  append_step (launch, mesh_reconstruct_assets_step_new ());
  append_step (launch, mesh_minecraft_process_step_new (session, target, policy));
  g_autofree gchar *post = mesh_instance_setting_string (instance, "PostExitCommand", "");
  if (*post)
    append_step (launch, mesh_launch_post_command_new (self->game));
  return launch;
}

static void
save_now (MeshInstance *instance)
{
  MeshMinecraftInstance *self = MESH_MINECRAFT_INSTANCE (instance);
  mesh_settings_save (self->settings, NULL);
}

static void
mesh_minecraft_instance_class_init (MeshMinecraftInstanceClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = finalize;
  MeshInstanceClass *instance = MESH_INSTANCE_CLASS (klass);
  instance->save_now = save_now;
  instance->path = instance_path;
  instance->can_launch = can_launch;
  instance->can_edit = can_edit;
  instance->can_export = can_edit;
  instance->create_update_task = create_update;
  instance->create_launch_task = create_launch;
  instance->environment = environment;
  instance->traits = traits;
  instance->variables = variables;
  instance->matches_log_path = is_minecraft_log;
  instance->description = description;
  instance->guess_level = guess_level;
}

static void
mesh_minecraft_instance_init (MeshMinecraftInstance *self)
{
  (void) self;
}

static void
register_inherited (MeshSettings *local, MeshSettings *global, const gchar *key, GVariant *fallback, const gchar *gate, MeshSettingKind kind)
{
  g_autoptr (GVariant) value = g_variant_ref_sink (fallback);
  MeshSetting *origin = global ? mesh_settings_lookup (global, key) : NULL;
  if (!origin && global)
    origin = mesh_settings_register_key (global, key, value);
  if (origin)
    {
      MeshSetting *link = mesh_settings_register_link (local, origin, gate ? mesh_settings_lookup (local, gate) : NULL, kind);
      if (link && (g_strcmp0 (gate, "OverrideJavaLocation") == 0 || g_strcmp0 (gate, "OverrideJavaArgs") == 0))
        mesh_setting_add_override_gate (link, mesh_settings_lookup (local, "OverrideJava"));
    }
  else
    mesh_settings_register_key (local, key, value);
}

static void
register_settings (MeshSettings *local, MeshSettings *global)
{
  const gchar *flags[] = { "OverrideJava", "OverrideJavaLocation", "OverrideJavaArgs", "OverrideWindow", "OverrideMemory",
                           "OverrideMCLaunchMethod", "OverrideNativeWorkarounds", "JoinWorldOnLaunch", "JoinServerOnLaunch",
                           "JoinSingleplayerWorldOnLaunch", "GlobalDataPacksEnabled", NULL };
  for (guint i = 0; flags[i]; ++i)
    mesh_settings_register_key (local, flags[i], g_variant_new_boolean (FALSE));
  const gchar *texts[] = { "LWJGLVersion", "ForgeVersion", "LiteloaderVersion", "JoinServerOnLaunchAddress",
                           "JoinSingleplayerWorldOnLaunchName", "GlobalDataPacksPath", "ExportName",
                           "ExportSummary", "ExportAuthor", NULL };
  for (guint i = 0; texts[i]; ++i)
    mesh_settings_register_key (local, texts[i], g_variant_new_string (""));
  const gchar *aliases[] = { "IntendedVersion", "MinecraftVersion", NULL };
  mesh_settings_register (local, aliases, g_variant_new_string (""));
  mesh_settings_register_key (local, "name", g_variant_new_string ("Unnamed Instance"));
  mesh_settings_register_key (local, "iconKey", g_variant_new_string ("default"));
  mesh_settings_register_key (local, "notes", g_variant_new_string (""));
  mesh_settings_register_key (local, "ExportVersion", g_variant_new_string ("1.0.0"));
  mesh_settings_register_key (local, "ExportOptionalFiles", g_variant_new_boolean (TRUE));
  mesh_settings_register_key (local, "ExportRecommendedRAM", g_variant_new_int64 (0));
  const gchar *fields[] = { "lastLaunchTime", "lastTimePlayed", "totalTimePlayed", "PackProvider",
                            "PackId", "PackSlug", "PackName", "PackUpdateUrl", "PackVersionId", "PackVersionLabel",
                            "PackIconUrl", "PackSourceUrl", "PackInstalledAt", "PackManifestSha512", NULL };
  for (guint i = 0; fields[i]; ++i)
    mesh_settings_register_key (local, fields[i], NULL);

  register_inherited (local, global, "JavaPath", g_variant_new_string (mesh_java_binary_name ()), "OverrideJavaLocation", MESH_SETTING_OVERRIDE);
  register_inherited (local, global, "JvmArgs", g_variant_new_string (""), "OverrideJavaArgs", MESH_SETTING_OVERRIDE);
  const gchar *java_properties[] = { "JavaVersion", "JavaArchitecture", "JavaVendor", NULL };
  for (guint i = 0; java_properties[i]; ++i)
    register_inherited (local, global, java_properties[i], g_variant_new_string (""), "OverrideJavaLocation", MESH_SETTING_PASSTHROUGH);
  register_inherited (local, global, "JavaTimestamp", g_variant_new_int64 (0), "OverrideJavaLocation", MESH_SETTING_PASSTHROUGH);
  register_inherited (local, global, "MinMemAlloc", g_variant_new_int64 (512), "OverrideMemory", MESH_SETTING_OVERRIDE);
  register_inherited (local, global, "MaxMemAlloc", g_variant_new_int64 (1024), "OverrideMemory", MESH_SETTING_OVERRIDE);
  register_inherited (local, global, "PermGen", g_variant_new_int64 (128), "OverrideMemory", MESH_SETTING_OVERRIDE);
  register_inherited (local, global, "MCLaunchMethod", g_variant_new_string (mesh_minecraft_launch_policy_value (MESH_MINECRAFT_LAUNCH_LAUNCHER_PART)), "OverrideMCLaunchMethod", MESH_SETTING_OVERRIDE);
  register_inherited (local, global, "UseNativeOpenAL", g_variant_new_boolean (FALSE), "OverrideNativeWorkarounds", MESH_SETTING_OVERRIDE);
  register_inherited (local, global, "UseNativeGLFW", g_variant_new_boolean (FALSE), "OverrideNativeWorkarounds", MESH_SETTING_OVERRIDE);
  register_inherited (local, global, "LaunchMaximized", g_variant_new_boolean (FALSE), "OverrideWindow", MESH_SETTING_OVERRIDE);
  register_inherited (local, global, "MinecraftWinWidth", g_variant_new_int64 (854), "OverrideWindow", MESH_SETTING_OVERRIDE);
  register_inherited (local, global, "MinecraftWinHeight", g_variant_new_int64 (480), "OverrideWindow", MESH_SETTING_OVERRIDE);
  mesh_settings_register_key (local, "OverrideConsole", g_variant_new_boolean (FALSE));
  register_inherited (local, global, "ShowConsole", g_variant_new_boolean (FALSE), "OverrideConsole", MESH_SETTING_OVERRIDE);
  register_inherited (local, global, "AutoCloseConsole", g_variant_new_boolean (FALSE), "OverrideConsole", MESH_SETTING_OVERRIDE);
  register_inherited (local, global, "ShowConsoleOnError", g_variant_new_boolean (TRUE), "OverrideConsole", MESH_SETTING_OVERRIDE);
  register_inherited (local, global, "ConsoleMaxLines", g_variant_new_int32 (100000), NULL, MESH_SETTING_PASSTHROUGH);
  register_inherited (local, global, "ConsoleOverflowStop", g_variant_new_boolean (TRUE), NULL, MESH_SETTING_PASSTHROUGH);
  mesh_settings_register_key (local, "OverrideGameTime", g_variant_new_boolean (FALSE));
  register_inherited (local, global, "ShowGameTime", g_variant_new_boolean (TRUE), "OverrideGameTime", MESH_SETTING_OVERRIDE);
  register_inherited (local, global, "RecordGameTime", g_variant_new_boolean (TRUE), "OverrideGameTime", MESH_SETTING_OVERRIDE);
  register_inherited (local, global, "PermGenVisible", g_variant_new_boolean (FALSE), NULL, MESH_SETTING_PASSTHROUGH);
  mesh_settings_register (local, (const gchar *[]){ "OverrideCommands", "OverrideLaunchCmd", NULL }, g_variant_new_boolean (FALSE));
  const gchar *commands[] = { "PreLaunchCommand", "PostExitCommand", "WrapperCommand", NULL };
  for (guint i = 0; commands[i]; ++i)
    register_inherited (local, global, commands[i], g_variant_new_string (""), "OverrideCommands", MESH_SETTING_OVERRIDE);
}

static void
init_paths (MeshMinecraftInstance *instance, const gchar *root, const gchar *shared)
{
  static const gchar *const paths[] = {
    [MESH_MINECRAFT_ASSETS] = "assets",
    [MESH_MINECRAFT_SHARED_LIBRARIES] = "libraries",
    [MESH_MINECRAFT_LOCAL_LIBRARIES] = "libraries",
    [MESH_MINECRAFT_JAR_MODS] = "jarmods",
    [MESH_MINECRAFT_NATIVES] = "natives",
    [MESH_MINECRAFT_BIN] = "bin",
    [MESH_MINECRAFT_RESOURCES] = "resources",
    [MESH_MINECRAFT_FML_LIBRARIES] = "lib",
    [MESH_MINECRAFT_SAVES] = "saves",
    [MESH_MINECRAFT_CORE_MODS] = "coremods",
    [MESH_MINECRAFT_RESOURCE_PACKS] = "resourcepacks",
    [MESH_MINECRAFT_TEXTURE_PACKS] = "texturepacks",
    [MESH_MINECRAFT_SHADER_PACKS] = "shaderpacks",
    [MESH_MINECRAFT_DATA_PACKS] = "datapacks",
    [MESH_MINECRAFT_MODS] = "mods",
  };
  g_autofree gchar *old_path = g_build_filename (root, "minecraft", NULL);
  g_autofree gchar *new_path = g_build_filename (root, ".minecraft", NULL);
  instance->game = g_strdup (g_file_test (old_path, G_FILE_TEST_IS_DIR) && !g_file_test (new_path, G_FILE_TEST_EXISTS) ? old_path : new_path);
  instance->mods = g_build_filename (instance->game, "mods", NULL);
  instance->config = g_build_filename (instance->game, "config", NULL);
  for (guint i = 0; i < G_N_ELEMENTS (paths); ++i)
    {
      const gchar *parent = i <= MESH_MINECRAFT_SHARED_LIBRARIES ? shared : i <= MESH_MINECRAFT_NATIVES ? root
                                                                                                        : instance->game;
      instance->paths[i] = g_build_filename (parent, paths[i], NULL);
    }
}

static MeshInstance *
load (const gchar *type, const gchar *root, MeshSettings *global, MeshSettings *local, gpointer data, GError **error)
{
  (void) error;
  MinecraftServices *services = data;
  if (g_strcmp0 (type, "Legacy") == 0)
    return mesh_legacy_instance_new (root, services->root, local);
  if (g_strcmp0 (type, "OneSix") != 0 && g_strcmp0 (type, "Minecraft") != 0)
    return NULL;
  MeshMinecraftInstance *instance = g_object_new (MESH_TYPE_MINECRAFT_INSTANCE, NULL);
  register_settings (local, global);
  instance->settings = g_object_ref (local);
  instance->global = global ? g_object_ref (global) : NULL;
  MeshInstanceSettings backend = mesh_settings_instance_backend (local);
  mesh_instance_initialize (MESH_INSTANCE (instance), root, &backend);
  init_paths (instance, root, services->root);
  instance->profile = mesh_pack_profile_new (root, services->index, local);
#ifdef MESH_MINECRAFT_HTTP
  instance->session = g_object_ref (services->session);
  instance->cache = g_object_ref (services->cache);
#endif
  if (!mesh_pack_profile_reload (instance->profile, NULL))
    mesh_instance_set_broken_version (MESH_INSTANCE (instance), TRUE);
  return MESH_INSTANCE (instance);
}

static gboolean
can_update (MeshInstance *instance, gpointer data)
{
  (void) data;
  return MESH_IS_MINECRAFT_INSTANCE (instance) && !mesh_instance_is_running (instance);
}

static void
reload_profile (MeshInstance *instance, gpointer data)
{
  (void) data;
  if (MESH_IS_MINECRAFT_INSTANCE (instance))
    {
      gboolean loaded = mesh_pack_profile_reload (MESH_MINECRAFT_INSTANCE (instance)->profile, NULL);
      mesh_instance_set_broken_version (instance, !loaded);
    }
}

static gchar *
find_sidecar (const gchar *path, gpointer data)
{
  (void) data;
  g_autofree gchar *folder = g_path_get_dirname (path);
  g_autofree gchar *filename = g_path_get_basename (path);
  g_autoptr (MeshModMetadataIndex) index = mesh_mod_metadata_index_new (folder);
  return mesh_mod_metadata_index_discover_sidecar (index, filename);
}

MeshInstanceProvider
mesh_minecraft_instance_provider (const gchar *data_directory, const gchar *const *metadata_mirrors)
{
  MinecraftServices *services = g_new0 (MinecraftServices, 1);
  services->root = mesh_fs_absolute (data_directory ? data_directory : ".");
  g_autofree gchar *metadata = g_build_filename (services->root, "meta", NULL);
  g_autoptr (MeshMirrors) mirrors = mesh_mirrors_new ();
  g_autoptr (MeshMetaSource) source = NULL;
#ifdef MESH_MINECRAFT_HTTP
  services->session = soup_session_new ();
  g_autofree gchar *cache_path = g_build_filename (services->root, "metacache", "index.json", NULL);
  services->cache = mesh_http_cache_new (cache_path);
  g_autofree gchar *libraries = g_build_filename (services->root, "libraries", NULL);
  g_autofree gchar *asset_indexes = g_build_filename (services->root, "assets", "indexes", NULL);
  mesh_http_cache_add_base (services->cache, "libraries", libraries);
  mesh_http_cache_add_base (services->cache, "asset_indexes", asset_indexes);
  mesh_http_cache_load (services->cache, NULL);
  source = mesh_meta_source_new (metadata, services->session, services->cache, mirrors, metadata_mirrors);
#else
  source = mesh_meta_source_new (metadata, NULL, NULL, mirrors, metadata_mirrors);
#endif
  services->index = mesh_meta_index_new (source);
  return (MeshInstanceProvider){ .load = load, .can_update = can_update, .reload_profile = reload_profile, .find_sidecar = find_sidecar, .data = services, .destroy = services_free };
}

#ifdef MESH_MINECRAFT_HTTP
MeshInstanceProvider
mesh_minecraft_instance_provider_shared (const gchar *directory, MeshMetaIndex *index, SoupSession *session, MeshHttpCache *cache)
{
  MinecraftServices *services = g_new0 (MinecraftServices, 1);
  services->root = mesh_fs_absolute (directory);
  services->index = g_object_ref (index);
  services->session = g_object_ref (session);
  services->cache = g_object_ref (cache);
  return (MeshInstanceProvider){ .load = load, .can_update = can_update, .reload_profile = reload_profile, .find_sidecar = find_sidecar, .data = services, .destroy = services_free };
}
#endif
