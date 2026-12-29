#include "mesh-assets-utils.h"
#include "mesh-minecraft-instance.h"

#include "mesh-auth-session.h"
#include "mesh-check-java.h"
#include "mesh-java-runtime.h"
#include "mesh-java-utils.h"
#include "mesh-launch-task.h"
#include "mesh-legacy-upgrade-task.h"
#include "mesh-zip.h"

#ifdef G_OS_UNIX
#include <glib/gstdio.h>
#endif

static void
put (const gchar *root, const gchar *relative, const gchar *text)
{
  g_autofree gchar *path = g_build_filename (root, relative, NULL);
  g_autoptr (GBytes) bytes = g_bytes_new (text, strlen (text));
  g_autoptr (GError) error = NULL;
  g_assert_true (mesh_fs_write (path, bytes, &error));
  g_assert_no_error (error);
}

static void
finished (MeshTask *task, GMainLoop *loop)
{
  (void) task;
  g_main_loop_quit (loop);
}

static void
run_task (MeshTask *task, MeshTaskState expected)
{
  g_autoptr (GMainLoop) loop = g_main_loop_new (NULL, FALSE);
  gulong handler = g_signal_connect (task, "finished", G_CALLBACK (finished), loop);
  g_assert_true (mesh_task_start (task));
  if (mesh_task_state (task) == MESH_TASK_RUNNING)
    g_main_loop_run (loop);
  g_signal_handler_disconnect (task, handler);
  if (mesh_task_state (task) != expected)
    {
      const GError *error = mesh_task_error (task);
      if (error)
        g_test_message ("%s", error->message);
    }
  g_assert_cmpint (mesh_task_state (task), ==, expected);
}

static void
instance_paths_and_update (void)
{
  g_autoptr (GError) error = NULL;
  g_autofree gchar *data = g_dir_make_tmp ("meshmc-instance-test-XXXXXX", &error);
  g_assert_no_error (error);
  g_autofree gchar *instances = g_build_filename (data, "instances", NULL);
  g_autofree gchar *root = g_build_filename (instances, "test-world", NULL);
  g_autofree gchar *groups = g_build_filename (data, "instgroups.json", NULL);
  g_autofree gchar *asset_file = g_build_filename (data, "asset-source.json", NULL);
  g_autofree gchar *game_file = g_build_filename (data, "main-source.jar", NULL);
  const gchar *const asset_text = "{\"objects\":{}}";
  const gchar *const jar_text = "jar";
  put (data, "asset-source.json", asset_text);
  put (data, "main-source.jar", jar_text);

  g_autofree gchar *asset_uri = g_filename_to_uri (asset_file, NULL, &error);
  g_assert_no_error (error);
  g_autofree gchar *game_uri = g_filename_to_uri (game_file, NULL, &error);
  g_assert_no_error (error);
  g_autofree gchar *asset_sha1 = g_compute_checksum_for_string (G_CHECKSUM_SHA1, asset_text, -1);
  g_autofree gchar *game_sha1 = g_compute_checksum_for_string (G_CHECKSUM_SHA1, jar_text, -1);
  g_autofree gchar *patch = g_strdup_printf (
      "{\"uid\":\"net.minecraft\",\"name\":\"Minecraft\",\"version\":\"1.9\",\"type\":\"release\",\"mainClass\":\"TestMain\","
      "\"javaVersion\":{\"majorVersion\":21},\"minecraftArguments\":\"--username ${auth_player_name}\","
      "\"mainJar\":{\"name\":\"com.mojang:minecraft:1.9:client\",\"downloads\":{\"artifact\":{\"url\":\"%s\",\"sha1\":\"%s\",\"size\":3}}},"
      "\"assetIndex\":{\"id\":\"test\",\"url\":\"%s\",\"sha1\":\"%s\",\"size\":%" G_GSIZE_FORMAT ",\"totalSize\":0}}",
      game_uri, game_sha1, asset_uri, asset_sha1, strlen (asset_text));
  put (root, "patches/net.minecraft.json", patch);
  put (root, "instance.cfg", "InstanceType=OneSix\nname=Test world\nOverrideMemory=true\nMinMemAlloc=768\nMaxMemAlloc=4096\nPermGen=128\n");
  put (root, "mmc-pack.json", "{\"formatVersion\":1,\"components\":[{\"uid\":\"net.minecraft\",\"important\":true}]}");
  put (root, "minecraft/options.txt", "version:211\nlastServer:localhost:25565\n");

  MeshInstanceProvider provider = mesh_minecraft_instance_provider (data, NULL);
  g_autoptr (MeshInstanceList) list = mesh_instance_list_new (NULL, instances, groups, &provider, &error);
  g_assert_no_error (error);
  g_assert_true (mesh_instance_list_reload (list, &error));
  g_assert_no_error (error);
  g_autoptr (MeshInstance) instance = mesh_instance_list_find (list, "test-world");
  g_assert_true (MESH_IS_MINECRAFT_INSTANCE (instance));
  g_assert_true (mesh_instance_can_launch (instance));
  g_autofree gchar *game_root = g_build_filename (root, "minecraft", NULL);
  g_assert_cmpstr (mesh_instance_path (instance, MESH_INSTANCE_GAME_ROOT), ==, game_root);
  MeshMinecraftInstance *minecraft = MESH_MINECRAFT_INSTANCE (instance);
  MeshGameOptions *options = mesh_minecraft_instance_options (minecraft);
  g_assert_true (mesh_game_options_is_loaded (options));
  g_assert_cmpint (mesh_game_options_version (options), ==, 211);
  g_autoptr (MeshGameOption) option = g_list_model_get_item (mesh_game_options_model (options), 0);
  g_assert_cmpstr (mesh_game_option_key (option), ==, "lastServer");
  g_assert_cmpstr (mesh_game_option_value (option), ==, "localhost:25565");
  g_autoptr (MeshTask) offline = mesh_instance_create_update_task (instance, FALSE);
  run_task (offline, MESH_TASK_SUCCEEDED);
#ifdef MESH_MINECRAFT_HTTP
  g_autoptr (MeshTask) online = mesh_instance_create_update_task (instance, TRUE);
  run_task (online, MESH_TASK_SUCCEEDED);
  g_autofree gchar *cached_jar = g_build_filename (data, "libraries", "com", "mojang", "minecraft", "1.9", "minecraft-1.9-client.jar", NULL);
  g_autofree gchar *cached_index = g_build_filename (data, "assets", "indexes", "test.json", NULL);
  g_assert_true (g_file_test (cached_jar, G_FILE_TEST_IS_REGULAR));
  g_assert_true (g_file_test (cached_index, G_FILE_TEST_IS_REGULAR));
#endif
  g_autoptr (MeshLaunchProfile) launch = mesh_minecraft_instance_build_profile (minecraft, &error);
  g_assert_no_error (error);
  g_assert_cmpstr (mesh_launch_profile_string (launch, "mainClass"), ==, "TestMain");
  MeshPackProfile *profile = mesh_minecraft_instance_profile (minecraft);
  g_assert_true (mesh_pack_profile_install_empty (profile, "test.extra", "A local patch", &error));
  g_assert_no_error (error);
  g_assert_true (mesh_pack_profile_set_enabled (profile, "test.extra", FALSE, &error));
  g_assert_no_error (error);
  g_assert_true (mesh_pack_profile_reload (profile, &error));
  g_assert_no_error (error);
  g_autoptr (MeshComponent) extra = mesh_pack_profile_lookup (profile, "test.extra");
  g_assert_false (mesh_component_enabled (extra));
  g_assert_true (mesh_pack_profile_remove (profile, "test.extra", &error));
  g_assert_no_error (error);

#ifdef G_OS_UNIX
#ifdef MESH_MINECRAFT_HTTP
  g_autofree gchar *java = g_build_filename (data, "configured-java", NULL);
  put (data, "configured-java", "#!/bin/sh\nif [ \"$1\" = -jar ]; then printf '%s\\n' 'java.version=21' 'os.arch=amd64' 'java.vendor=test'; exit 0; fi\nprintf '%s\\n' \"$@\" > launched.txt\n"
                                "case \"$*\" in *org.gnome.gitlab.msduman.meshmc.EntryPoint*)\n"
                                "  while IFS= read -r line; do printf '%s\\n' \"$line\"; [ \"$line\" = launch ] && break; done > launch-script.txt;;\n"
                                "esac\n");
  g_assert_cmpint (g_chmod (java, 0700), ==, 0);
  g_assert_true (mesh_instance_set_setting (instance, "JavaPath", g_variant_new_string (java), &error));
  g_assert_cmpstr (mesh_instance_setting_string (instance, "MCLaunchMethod", ""), ==, "LauncherPart");
  g_assert_true (mesh_instance_set_setting (instance, "MCLaunchMethod", g_variant_new_string ("Auto"), &error));
  g_assert_true (mesh_instance_set_setting (instance, "MinecraftWinWidth", g_variant_new_int64 (1280), &error));
  g_assert_true (mesh_instance_set_setting (instance, "MinecraftWinHeight", g_variant_new_int64 (720), &error));
  g_assert_no_error (error);
  g_autoptr (MeshAuthSession) auth = mesh_auth_session_new_demo ("TestPlayer");
  g_assert_true (mesh_auth_session_make_offline (auth, "TestPlayer"));
  g_autoptr (MeshLaunchTask) task = mesh_instance_create_launch_task (instance, G_OBJECT (auth), NULL);
  g_assert_nonnull (task);
  run_task (MESH_TASK (task), MESH_TASK_SUCCEEDED);
  g_assert_null (mesh_instance_launch_task (instance));
  const MeshJavaCheckResult *configured_java = mesh_launch_task_java (task);
  g_assert_nonnull (configured_java);
  g_assert_cmpstr (configured_java->path, ==, java);
  g_assert_true (mesh_instance_launch_log (instance) == mesh_launch_task_log_model (task));
  g_assert_cmpuint (g_list_model_get_n_items (mesh_log_model_items (mesh_instance_launch_log (instance))), >, 0);
  g_autofree gchar *launched = g_build_filename (game_root, "launched.txt", NULL);
  g_autofree gchar *arguments = NULL;
  g_assert_true (g_file_get_contents (launched, &arguments, NULL, &error));
  g_assert_no_error (error);
  g_assert_nonnull (strstr (arguments, "TestMain\n--username\nTestPlayer\n"));
  g_assert_nonnull (strstr (arguments, "-Xms768m\n"));
  g_assert_nonnull (strstr (arguments, "-Xmx4096m\n"));
  g_assert_nonnull (strstr (arguments, "--width\n1280\n--height\n720\n"));
  g_assert_nonnull (strstr (arguments, "-XX:-UseBASE64Intrinsics\n"));
  g_assert_null (strstr (arguments, "-XX:PermSize="));
#ifdef __APPLE__
  g_assert_nonnull (strstr (arguments, "-Xdock:icon=icon.png\n"));
  g_assert_nonnull (strstr (arguments, "-Xdock:name=MeshMC: Test world\n"));
#endif
  g_assert_nonnull (strstr (arguments, "-Dmultimc.instance.title="));
  g_assert_nonnull (strstr (arguments, "-Dmultimc.instance.icon="));
  g_autofree gchar *auto_log = mesh_log_model_to_text (mesh_instance_launch_log (instance));
  g_assert_nonnull (strstr (auto_log, "Checking configured Java:"));
  g_assert_nonnull (strstr (auto_log, "from the configured Java setting:"));
  g_assert_nonnull (strstr (auto_log, java));
  g_assert_nonnull (strstr (auto_log, "Launching Minecraft directly.\n"));
  g_assert_true (mesh_instance_set_setting (instance, "MinecraftWinWidth", g_variant_new_int64 (1), &error));
  g_assert_true (mesh_instance_set_setting (instance, "MinecraftWinHeight", g_variant_new_int64 (1), &error));
  g_assert_no_error (error);
  g_autoptr (MeshLaunchTask) restored_size = mesh_instance_create_launch_task (instance, G_OBJECT (auth), NULL);
  run_task (MESH_TASK (restored_size), MESH_TASK_SUCCEEDED);
  g_clear_pointer (&arguments, g_free);
  g_assert_true (g_file_get_contents (launched, &arguments, NULL, &error));
  g_assert_no_error (error);
  g_assert_nonnull (strstr (arguments, "--width\n854\n--height\n480\n"));

  const gchar *native_base = mesh_minecraft_instance_path (minecraft, MESH_MINECRAFT_NATIVES);
  g_autofree gchar *first_native = g_strdup (mesh_launch_task_create_native_directory (task, native_base, &error));
  g_assert_no_error (error);
  g_autofree gchar *second_native = g_strdup (mesh_launch_task_create_native_directory (restored_size, native_base, &error));
  g_assert_no_error (error);
  g_assert_cmpstr (first_native, !=, second_native);
  g_assert_true (g_file_test (first_native, G_FILE_TEST_IS_DIR));
  g_assert_true (g_file_test (second_native, G_FILE_TEST_IS_DIR));
  g_clear_object (&task);
  g_assert_false (g_file_test (first_native, G_FILE_TEST_EXISTS));
  g_assert_true (g_file_test (second_native, G_FILE_TEST_IS_DIR));
  g_clear_object (&restored_size);
  g_assert_false (g_file_test (second_native, G_FILE_TEST_EXISTS));

  g_autofree gchar *launcher_jar = mesh_java_find_launch_jar (".", "MeshLaunch.jar");
  if (launcher_jar)
    {
      g_assert_true (mesh_instance_set_setting (instance, "MCLaunchMethod", g_variant_new_string ("LauncherPart"), &error));
      g_assert_no_error (error);
      g_autoptr (MeshLaunchTask) wrapper = mesh_instance_create_launch_task (instance, G_OBJECT (auth), NULL);
      g_assert_nonnull (wrapper);
      run_task (MESH_TASK (wrapper), MESH_TASK_SUCCEEDED);
      g_autofree gchar *wrapper_log = mesh_log_model_to_text (mesh_instance_launch_log (instance));
      g_assert_nonnull (strstr (wrapper_log, "Launching Minecraft through the launcher part (instance settings).\n"));
      g_autofree gchar *script = g_build_filename (game_root, "launch-script.txt", NULL);
      g_autofree gchar *commands = NULL;
      g_assert_true (g_file_get_contents (script, &commands, NULL, &error));
      g_assert_no_error (error);
      g_assert_nonnull (strstr (commands, "mainClass TestMain\n"));
      g_assert_nonnull (strstr (commands, "windowParams 854x480\n"));
      g_assert_nonnull (strstr (commands, "param TestPlayer\n"));
      g_assert_true (g_str_has_suffix (commands, "launcher onesix\nlaunch\n"));

      g_assert_true (mesh_instance_set_setting (instance, "LaunchMaximized", g_variant_new_boolean (TRUE), &error));
      g_assert_no_error (error);
      g_autoptr (MeshLaunchTask) maximized = mesh_instance_create_launch_task (instance, G_OBJECT (auth), NULL);
      g_assert_nonnull (maximized);
      run_task (MESH_TASK (maximized), MESH_TASK_SUCCEEDED);
      g_clear_pointer (&commands, g_free);
      g_assert_true (g_file_get_contents (script, &commands, NULL, &error));
      g_assert_no_error (error);
      g_assert_nonnull (strstr (commands, "windowParams max\n"));
    }
  g_assert_true (mesh_instance_set_setting (instance, "MCLaunchMethod", g_variant_new_string ("DirectJava"), &error));
  g_assert_true (mesh_instance_set_setting (instance, "LaunchMaximized", g_variant_new_boolean (TRUE), &error));
  g_assert_no_error (error);
  g_autoptr (MeshLaunchTask) direct_maximized = mesh_instance_create_launch_task (instance, G_OBJECT (auth), NULL);
  g_assert_nonnull (direct_maximized);
  run_task (MESH_TASK (direct_maximized), MESH_TASK_SUCCEEDED);
  g_clear_pointer (&arguments, g_free);
  g_assert_true (g_file_get_contents (launched, &arguments, NULL, &error));
  g_assert_no_error (error);
  g_assert_null (strstr (arguments, "--width\n"));
  g_assert_null (strstr (arguments, "--height\n"));

  g_autofree gchar *managed_java = g_build_filename (data, "java", "fallback", "bin", "java", NULL);
  const MeshJavaPlatform *platform = mesh_java_runtime_platform ();
  g_autofree gchar *fallback_script = g_strdup_printf ("#!/bin/sh\nif [ \"$1\" = -jar ]; then printf '%%s\\n' 'java.version=21.0.999' 'os.arch=%s' 'java.vendor=fallback'; exit 0; fi\nprintf '%%s\\n' \"$@\" > launched.txt\n",
                                                       platform ? platform->arch : "amd64");
  put (data, "java/fallback/bin/java", fallback_script);
  g_assert_cmpint (g_chmod (managed_java, 0700), ==, 0);
  g_autofree gchar *old_java = g_build_filename (data, "old-java", NULL);
  put (data, "old-java", "#!/bin/sh\nprintf '%s\\n' 'java.version=1.8.0_202' 'os.arch=amd64' 'java.vendor=old'\n");
  g_assert_cmpint (g_chmod (old_java, 0700), ==, 0);
  g_assert_true (mesh_instance_set_setting (instance, "JavaPath", g_variant_new_string (old_java), &error));
  g_assert_true (mesh_instance_set_setting (instance, "JavaVersion", g_variant_new_string ("1.8.0_202"), &error));
  g_assert_no_error (error);
  g_autoptr (MeshLaunchTask) fallback = mesh_instance_create_launch_task (instance, G_OBJECT (auth), NULL);
  run_task (MESH_TASK (fallback), MESH_TASK_SUCCEEDED);
  const MeshJavaCheckResult *selected = mesh_launch_task_java (fallback);
  g_assert_nonnull (selected);
  g_assert_cmpint (selected->version.major, ==, 21);
  g_assert_cmpstr (selected->path, ==, managed_java);
  g_autofree gchar *fallback_log = mesh_log_model_to_text (mesh_instance_launch_log (instance));
  g_assert_nonnull (strstr (fallback_log, "This instance requires Java 21."));
  g_assert_nonnull (strstr (fallback_log, "from installed Java scan:"));
  g_autofree gchar *saved_path = mesh_instance_setting_string (instance, "JavaPath", "");
  g_autofree gchar *saved_version = mesh_instance_setting_string (instance, "JavaVersion", "");
  g_assert_cmpstr (saved_path, ==, old_java);
  g_assert_cmpstr (saved_version, ==, "1.8.0_202");

  /* Configurations from the Old-Qt branch carry the historical "MeshMCPart" value. Like the
   * Qt side, an invalid method stops the launch with a fatal message instead of starting the game. */
  g_assert_true (mesh_instance_set_setting (instance, "MCLaunchMethod", g_variant_new_string ("MeshMCPart"), &error));
  g_assert_no_error (error);
  g_assert_cmpint (g_remove (launched), ==, 0);
  g_autoptr (MeshLaunchTask) invalid = mesh_instance_create_launch_task (instance, G_OBJECT (auth), NULL);
  g_assert_nonnull (invalid);
  run_task (MESH_TASK (invalid), MESH_TASK_SUCCEEDED);
  g_autofree gchar *invalid_log = mesh_log_model_to_text (mesh_instance_launch_log (instance));
  g_assert_nonnull (strstr (invalid_log, "Selected launch method \"MeshMCPart\" is not valid."));
  g_assert_false (g_file_test (launched, G_FILE_TEST_EXISTS));
#endif
#endif
  g_clear_object (&instance);
  g_clear_object (&list);
  g_assert_true (mesh_fs_remove (data, &error));
  g_assert_no_error (error);
}

typedef struct
{
  GMainLoop *loop;
  gboolean success;
  GError *error;
} UpgradeResult;

static void
upgraded (GObject *source, GAsyncResult *result, gpointer data)
{
  UpgradeResult *upgrade = data;
  upgrade->success = mesh_instance_task_run_finish (MESH_INSTANCE_TASK (source), result, &upgrade->error);
  g_main_loop_quit (upgrade->loop);
}

static void
upgrade_legacy_instance (void)
{
  g_autoptr (GError) error = NULL;
  g_autofree gchar *data = g_dir_make_tmp ("meshmc-legacy-upgrade-XXXXXX", &error);
  g_assert_no_error (error);
  g_autofree gchar *instances = g_build_filename (data, "instances", NULL);
  g_autofree gchar *source = g_build_filename (instances, "old", NULL);
  g_autofree gchar *staging = g_build_filename (data, "upgrade", NULL);
  g_autofree gchar *groups = g_build_filename (data, "groups.json", NULL);
  put (source, "instance.cfg", "InstanceType=Legacy\nname=Old\nJarVersion=1.5.2\n");
  put (source, ".minecraft/bin/mcbackup.jar", "base JAR test");
  put (source, ".minecraft/saves/my-world/state", "world file test");
  put (source, "instMods/example.zip", "mod test");
  put (source, "modlist", "example.zip\n");

  MeshInstanceProvider provider = mesh_minecraft_instance_provider (data, NULL);
  g_autoptr (MeshInstanceList) list = mesh_instance_list_new (NULL, instances, groups, &provider, &error);
  g_assert_no_error (error);
  g_assert_true (mesh_instance_list_reload (list, &error));
  g_assert_no_error (error);
  g_autoptr (MeshInstance) old = mesh_instance_list_find (list, "old");
  g_assert_true (MESH_IS_LEGACY_INSTANCE (old));
  g_assert_false (mesh_instance_can_launch (old));
  g_autoptr (MeshInstanceTask) task = mesh_legacy_upgrade_task_new (MESH_LEGACY_INSTANCE (old));
  MeshInstanceTaskOptions options = { .staging_path = staging, .name = "Upgraded" };
  mesh_instance_task_configure (task, &options);
  g_autoptr (GMainLoop) loop = g_main_loop_new (NULL, FALSE);
  UpgradeResult result = { .loop = loop };
  mesh_instance_task_run_async (task, NULL, upgraded, &result);
  g_main_loop_run (loop);
  g_assert_no_error (result.error);
  g_assert_true (result.success);
  g_autoptr (MeshPackProfile) pack = mesh_pack_profile_new (staging, NULL, NULL);
  g_assert_true (mesh_pack_profile_reload (pack, &error));
  g_assert_no_error (error);
  g_autoptr (MeshComponent) minecraft = mesh_pack_profile_lookup (pack, "net.minecraft");
  g_autoptr (MeshComponent) custom = mesh_pack_profile_lookup (pack, "customjar");
  g_assert_cmpstr (mesh_component_version (minecraft), ==, "1.5.2");
  g_assert_nonnull (mesh_version_file_main_jar (mesh_component_patch (custom)));
  g_assert_cmpuint (g_list_model_get_n_items (mesh_pack_profile_model (pack)), ==, 3);
  g_autofree gchar *world = g_build_filename (staging, ".minecraft", "saves", "my-world", "state", NULL);
  g_assert_true (g_file_test (world, G_FILE_TEST_IS_REGULAR));
  g_autofree gchar *old_config = g_build_filename (source, "instance.cfg", NULL);
  g_autofree gchar *raw = NULL;
  g_assert_true (g_file_get_contents (old_config, &raw, NULL, &error));
  g_assert_no_error (error);
  g_assert_nonnull (strstr (raw, "InstanceType=Legacy"));

  g_clear_object (&old);
  g_clear_object (&list);
  g_assert_true (mesh_fs_remove (data, &error));
  g_assert_no_error (error);
}

static void
resolve_local_dependencies (void)
{
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-components-test-XXXXXX", &error);
  g_assert_no_error (error);
  put (root, "mmc-pack.json", "{\"formatVersion\":1,\"components\":[{\"uid\":\"patch.main\",\"important\":true}]}");
  put (root, "patches/patch.main.json",
       "{\"uid\":\"patch.main\",\"requires\":[{\"uid\":\"patch.dep\",\"equals\":\"2.0\"}]}");
  put (root, "patches/patch.dep.json", "{\"uid\":\"patch.dep\",\"version\":\"2.0\",\"+traits\":[\"resolved\"]}");

  g_autoptr (MeshPackProfile) profile = mesh_pack_profile_new (root, NULL, NULL);
  g_assert_true (mesh_pack_profile_reload (profile, &error));
  g_assert_no_error (error);
  g_autoptr (MeshTask) check = mesh_pack_profile_create_update (profile, MESH_NET_OFFLINE, FALSE);
  run_task (check, MESH_TASK_FAILED);
  g_assert_cmpuint (g_list_model_get_n_items (mesh_pack_profile_model (profile)), ==, 1);
  g_autoptr (MeshTask) update = mesh_pack_profile_create_update (profile, MESH_NET_ONLINE, TRUE);
  run_task (update, MESH_TASK_SUCCEEDED);
  GListModel *model = mesh_pack_profile_model (profile);
  g_assert_cmpuint (g_list_model_get_n_items (model), ==, 2);
  g_autoptr (MeshComponent) dependency = g_list_model_get_item (model, 0);
  g_assert_cmpstr (mesh_component_uid (dependency), ==, "patch.dep");
  g_assert_cmpstr (mesh_component_version (dependency), ==, "2.0");
  g_assert_true (mesh_component_dependency_only (dependency));
  g_autoptr (MeshLaunchProfile) launch = mesh_pack_profile_build_launch (profile, MESH_OS_LINUX, &error);
  g_assert_no_error (error);
  g_assert_true (mesh_launch_profile_has_trait (launch, "resolved"));
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

static void
loaders_and_component_order (void)
{
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-component-order-XXXXXX", &error);
  g_assert_no_error (error);
  g_autoptr (MeshPackProfile) profile = mesh_pack_profile_new (root, NULL, NULL);
  const gchar *game = "net.minecraft", *fabric = "net.fabricmc.fabric-loader", *neo = "net.neoforged";
  g_assert_true (mesh_pack_profile_set_version (profile, game, "1.20.1", TRUE, &error));
  g_assert_true (mesh_pack_profile_set_version (profile, fabric, "0.16.0", FALSE, &error));
  g_assert_false (mesh_pack_profile_can_install_loader (profile, neo));
  g_assert_false (mesh_pack_profile_set_version (profile, neo, "47.1.106", FALSE, &error));
  g_assert_error (error, G_IO_ERROR, G_IO_ERROR_EXISTS);
  g_clear_error (&error);
  g_assert_false (mesh_pack_profile_install_empty (profile, neo, "NeoForge", &error));
  g_assert_error (error, G_IO_ERROR, G_IO_ERROR_EXISTS);
  g_clear_error (&error);
  g_autofree gchar *conflicting_patch = mesh_pack_profile_patch_path (profile, neo);
  g_assert_false (g_file_test (conflicting_patch, G_FILE_TEST_EXISTS));
  g_assert_true (mesh_pack_profile_set_version (profile, "example.third", "1", FALSE, &error));
  g_assert_true (mesh_pack_profile_move (profile, 0, 2, &error));
  g_assert_true (mesh_pack_profile_reload (profile, &error));
  g_assert_no_error (error);
  GListModel *items = mesh_pack_profile_model (profile);
  g_assert_cmpuint (g_list_model_get_n_items (items), ==, 3);
  const gchar *order[] = { "example.third", fabric, game };
  for (guint i = 0; i < G_N_ELEMENTS (order); ++i)
    {
      g_autoptr (MeshComponent) item = g_list_model_get_item (items, i);
      g_assert_cmpstr (mesh_component_uid (item), ==, order[i]);
    }
  g_assert_true (mesh_pack_profile_set_enabled (profile, fabric, FALSE, &error));
  g_assert_true (mesh_pack_profile_can_install_loader (profile, neo));
  g_assert_true (mesh_pack_profile_set_version (profile, neo, "47.1.106", FALSE, &error));
  g_assert_false (mesh_pack_profile_set_enabled (profile, fabric, TRUE, &error));
  g_assert_error (error, G_IO_ERROR, G_IO_ERROR_EXISTS);
  g_clear_error (&error);
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

static void
java_settings_inheritance (void)
{
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-java-inheritance-XXXXXX", &error);
  g_assert_no_error (error);
  put (root, "instances/test/instance.cfg",
       "InstanceType=OneSix\nOverrideMemory=false\nMinMemAlloc=640\nMaxMemAlloc=1536\n"
       "PermGen=256\nOverrideJavaArgs=false\nJvmArgs=-Dsource=instance\n");
  put (root, "instances/test/mmc-pack.json", "{\"formatVersion\":1,\"components\":[]}");
  put (root, "instances/bare/instance.cfg", "InstanceType=OneSix\n");
  put (root, "instances/bare/mmc-pack.json", "{\"formatVersion\":1,\"components\":[]}");
  g_autoptr (MeshSettings) settings = mesh_settings_new ();
  mesh_settings_register_key (settings, "MinMemAlloc", g_variant_new_int32 (1024));
  mesh_settings_register_key (settings, "MaxMemAlloc", g_variant_new_int32 (4096));
  mesh_settings_register_key (settings, "JvmArgs", g_variant_new_string ("-Dsource=global \"-Dtitle=Two Words\""));
  mesh_settings_register_key (settings, "JavaVersion", g_variant_new_string ("21"));
  g_autofree gchar *instances = g_build_filename (root, "instances", NULL);
  g_autofree gchar *groups = g_build_filename (root, "groups.json", NULL);
  MeshInstanceProvider provider = mesh_minecraft_instance_provider (root, NULL);
  g_autoptr (MeshInstanceList) list = mesh_instance_list_new (settings, instances, groups, &provider, &error);
  g_assert_no_error (error);
  g_autoptr (MeshInstance) instance = mesh_instance_list_find (list, "test");
  g_assert_true (MESH_IS_MINECRAFT_INSTANCE (instance));

  MeshMinecraftInstance *minecraft = MESH_MINECRAFT_INSTANCE (instance);
  g_auto (GStrv) inherited = mesh_minecraft_instance_java_arguments (minecraft);
  g_assert_true (g_strv_contains ((const gchar *const *) inherited, "-Xms1024m"));
  g_assert_true (g_strv_contains ((const gchar *const *) inherited, "-Xmx4096m"));
  g_assert_true (g_strv_contains ((const gchar *const *) inherited, "-Dsource=global"));
  g_assert_true (g_strv_contains ((const gchar *const *) inherited, "-Dtitle=Two Words"));
  g_assert_false (g_strv_contains ((const gchar *const *) inherited, "-Dsource=instance"));

  g_autoptr (MeshInstance) bare = mesh_instance_list_find (list, "bare");
  g_assert_true (MESH_IS_MINECRAFT_INSTANCE (bare));
  g_auto (GStrv) bare_arguments = mesh_minecraft_instance_java_arguments (MESH_MINECRAFT_INSTANCE (bare));
  g_assert_true (g_strv_contains ((const gchar *const *) bare_arguments, "-Xms1024m"));
  g_assert_true (g_strv_contains ((const gchar *const *) bare_arguments, "-Xmx4096m"));

  g_assert_true (mesh_instance_set_setting (instance, "OverrideMemory", g_variant_new_boolean (TRUE), &error));
  g_assert_true (mesh_instance_set_setting (instance, "OverrideJavaArgs", g_variant_new_boolean (TRUE), &error));
  g_assert_true (mesh_instance_set_setting (instance, "OverrideJavaLocation", g_variant_new_boolean (TRUE), &error));
  g_assert_true (mesh_instance_set_setting (instance, "JavaVersion", g_variant_new_string ("1.7.0_80"), &error));
  g_assert_no_error (error);
  g_auto (GStrv) overridden = mesh_minecraft_instance_java_arguments (minecraft);
  g_assert_true (g_strv_contains ((const gchar *const *) overridden, "-Xms640m"));
  g_assert_true (g_strv_contains ((const gchar *const *) overridden, "-Xmx1536m"));
  g_assert_true (g_strv_contains ((const gchar *const *) overridden, "-Dsource=instance"));
  g_assert_true (g_strv_contains ((const gchar *const *) overridden, "-XX:PermSize=256m"));
  g_assert_false (g_strv_contains ((const gchar *const *) overridden, "-XX:-UseBASE64Intrinsics"));
  g_assert_true (mesh_instance_set_setting (instance, "OverrideMemory", g_variant_new_boolean (FALSE), &error));
  g_assert_true (mesh_settings_set (settings, "MaxMemAlloc", g_variant_new_int32 (6144), &error));
  g_assert_no_error (error);
  g_auto (GStrv) updated = mesh_minecraft_instance_java_arguments (minecraft);
  g_assert_true (g_strv_contains ((const gchar *const *) updated, "-Xmx6144m"));
  g_assert_false (g_strv_contains ((const gchar *const *) updated, "-Xmx1536m"));
  g_clear_object (&bare);
  g_clear_object (&instance);
  g_clear_object (&list);
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

static void
qt_instance_settings (void)
{
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-qt-settings-XXXXXX", &error);
  g_assert_no_error (error);
  put (root, "instances/legacy/instance.cfg",
       "InstanceType=OneSix\nOverrideLaunchCmd=true\nPreLaunchCmd=instance-pre\nPostExitCmd=instance-post\n");
  put (root, "instances/configured/instance.cfg",
       "InstanceType=OneSix\nExportVersion=2.4\nExportOptionalFiles=false\n");
  put (root, "instances/legacy/mmc-pack.json", "{\"formatVersion\":1,\"components\":[]}");
  put (root, "instances/configured/mmc-pack.json", "{\"formatVersion\":1,\"components\":[]}");
  g_autoptr (MeshSettings) settings = mesh_settings_new ();
  mesh_settings_register (settings, (const gchar *[]){ "PreLaunchCommand", "PreLaunchCmd", NULL },
                          g_variant_new_string ("global-pre"));
  mesh_settings_register (settings, (const gchar *[]){ "PostExitCommand", "PostExitCmd", NULL },
                          g_variant_new_string ("global-post"));
  g_autofree gchar *instances = g_build_filename (root, "instances", NULL);
  g_autofree gchar *groups = g_build_filename (root, "groups.json", NULL);
  MeshInstanceProvider provider = mesh_minecraft_instance_provider (root, NULL);
  g_autoptr (MeshInstanceList) list = mesh_instance_list_new (settings, instances, groups, &provider, &error);
  g_assert_no_error (error);
  g_autoptr (MeshInstance) legacy = mesh_instance_list_find (list, "legacy");
  g_autoptr (MeshInstance) configured = mesh_instance_list_find (list, "configured");
  g_assert_nonnull (legacy);
  g_assert_nonnull (configured);

  g_assert_true (mesh_instance_setting_boolean (legacy, "OverrideCommands"));
  g_autofree gchar *pre = mesh_instance_setting_string (legacy, "PreLaunchCommand", NULL);
  g_autofree gchar *post = mesh_instance_setting_string (legacy, "PostExitCommand", NULL);
  g_assert_cmpstr (pre, ==, "instance-pre");
  g_assert_cmpstr (post, ==, "instance-post");
  g_assert_true (mesh_instance_set_setting (legacy, "OverrideCommands", g_variant_new_boolean (FALSE), &error));
  g_assert_no_error (error);
  g_autofree gchar *global_pre = mesh_instance_setting_string (legacy, "PreLaunchCommand", NULL);
  g_autofree gchar *global_post = mesh_instance_setting_string (legacy, "PostExitCommand", NULL);
  g_assert_cmpstr (global_pre, ==, "global-pre");
  g_assert_cmpstr (global_post, ==, "global-post");

  g_autofree gchar *default_version = mesh_instance_setting_string (legacy, "ExportVersion", NULL);
  g_autofree gchar *saved_version = mesh_instance_setting_string (configured, "ExportVersion", NULL);
  g_assert_cmpstr (default_version, ==, "1.0.0");
  g_assert_true (mesh_instance_setting_boolean (legacy, "ExportOptionalFiles"));
  g_assert_cmpstr (saved_version, ==, "2.4");
  g_assert_false (mesh_instance_setting_boolean (configured, "ExportOptionalFiles"));
  g_clear_object (&configured);
  g_clear_object (&legacy);
  g_clear_object (&list);
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

static void
playtime_persistence (void)
{
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-playtime-XXXXXX", &error);
  g_assert_no_error (error);
  put (root, "instances/first/instance.cfg",
       "InstanceType=OneSix\ntotalTimePlayed=3600\nlastTimePlayed=120\nOverrideGameTime=true\nRecordGameTime=false\n");
  put (root, "instances/second/instance.cfg", "InstanceType=OneSix\ntotalTimePlayed=1800\nlastTimePlayed=60\n");
  put (root, "instances/first/mmc-pack.json", "{\"formatVersion\":1,\"components\":[]}");
  put (root, "instances/second/mmc-pack.json", "{\"formatVersion\":1,\"components\":[]}");
  g_autofree gchar *instances = g_build_filename (root, "instances", NULL);
  g_autofree gchar *groups = g_build_filename (root, "groups.json", NULL);
  MeshInstanceProvider provider = mesh_minecraft_instance_provider (root, NULL);
  g_autoptr (MeshInstanceList) list = mesh_instance_list_new (NULL, instances, groups, &provider, &error);
  g_assert_no_error (error);
  g_autoptr (MeshInstance) first = mesh_instance_list_find (list, "first");
  g_assert_nonnull (first);
  g_assert_cmpint (mesh_instance_list_total_playtime (list), ==, 5400);
  mesh_instance_set_running (first, TRUE);
  mesh_instance_set_running (first, FALSE);
  g_assert_cmpint (mesh_instance_last_playtime (first), ==, 120);
  g_assert_cmpint (mesh_instance_list_total_playtime (list), ==, 5400);

  mesh_instance_reset_playtime (first);
  g_assert_cmpint (mesh_instance_list_total_playtime (list), ==, 1800);
  g_clear_object (&first);
  g_clear_object (&list);
  provider = mesh_minecraft_instance_provider (root, NULL);
  list = mesh_instance_list_new (NULL, instances, groups, &provider, &error);
  g_assert_no_error (error);
  first = mesh_instance_list_find (list, "first");
  g_assert_nonnull (first);
  g_assert_cmpint (mesh_instance_last_playtime (first), ==, 0);
  g_assert_cmpint (mesh_instance_total_playtime (first), ==, 0);
  g_assert_cmpint (mesh_instance_list_total_playtime (list), ==, 1800);
  g_clear_object (&first);
  g_clear_object (&list);
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

static void
project_legacy_assets (void)
{
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-assets-test-XXXXXX", &error);
  g_assert_no_error (error);
  g_autofree gchar *assets = g_build_filename (root, "assets", NULL);
  g_autofree gchar *resources = g_build_filename (root, "resources", NULL);
  g_autofree gchar *hash = g_compute_checksum_for_string (G_CHECKSUM_SHA1, "example", -1);
  g_autofree gchar *entry = g_strdup_printf ("objects/%.2s/%s", hash, hash);
  put (assets, entry, "example");
  g_autofree gchar *json = g_strdup_printf (
      "{\"virtual\":true,\"map_to_resources\":true,\"objects\":{"
      "\"icons/icon.png\":{\"hash\":\"%s\",\"size\":7},\"icons/alias.png\":{\"hash\":\"%s\",\"size\":7}}}",
      hash, hash);
  put (assets, "indexes/classic.json", json);
  g_autoptr (MeshAssetsIndex) index = mesh_assets_index_read (assets, "classic", &error);
  g_assert_no_error (error);
  g_assert_true (mesh_assets_reconstruct (index, assets, "classic", resources, NULL, &error));
  g_assert_no_error (error);
  g_autofree gchar *target = mesh_assets_game_path (index, assets, "classic", resources);
  g_autofree gchar *icon = g_build_filename (target, "icons", "icon.png", NULL);
  g_autofree gchar *alias = g_build_filename (target, "icons", "alias.png", NULL);
  g_assert_true (g_file_test (icon, G_FILE_TEST_IS_REGULAR));
  g_assert_true (g_file_test (alias, G_FILE_TEST_IS_REGULAR));
  g_assert_false (g_file_test (resources, G_FILE_TEST_EXISTS));

  g_autofree gchar *bad = g_strdup_printf ("{\"objects\":{\"../escape\":{\"hash\":\"%s\",\"size\":7}}}", hash);
  g_autoptr (GBytes) bytes = g_bytes_new (bad, strlen (bad));
  g_autoptr (MeshAssetsIndex) rejected = mesh_assets_index_parse (bytes, &error);
  g_assert_null (rejected);
  g_assert_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA);
  g_clear_error (&error);
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

#ifdef MESH_MINECRAFT_HTTP
typedef struct
{
  GUri *server;
  const MeshJavaPlatform *platform;
  GBytes *archive;
  gchar *manifest;
  const gchar *script;
  gboolean fallback, legacy;
  guint mojang_requests, adoptium_requests;
} JavaCatalogFixture;

static void
route_java_request (SoupSession *session, SoupMessage *message, JavaCatalogFixture *fixture)
{
  (void) session;
  GUri *uri = soup_message_get_uri (message);
  g_autoptr (GUri) local = g_uri_build (G_URI_FLAGS_ENCODED, g_uri_get_scheme (fixture->server), NULL,
                                        g_uri_get_host (fixture->server), g_uri_get_port (fixture->server),
                                        g_uri_get_path (uri), g_uri_get_query (uri), NULL);
  soup_message_set_uri (message, local);
}

static void
java_catalog_response (SoupServer *server, SoupServerMessage *message, const gchar *path, GHashTable *query, gpointer data)
{
  (void) server;
  JavaCatalogFixture *fixture = data;
  const gchar *body;
  g_autofree gchar *json = NULL;
  if (g_str_has_suffix (path, "/all.json"))
    {
      ++fixture->mojang_requests;
      if (fixture->fallback)
        {
          soup_server_message_set_status (message, SOUP_STATUS_SERVICE_UNAVAILABLE, NULL);
          return;
        }
      g_autofree gchar *sha1 = g_compute_checksum_for_string (G_CHECKSUM_SHA1, fixture->manifest, -1);
      if (fixture->legacy)
        json = g_strdup_printf ("{\"mac-os-arm64\":{\"jre-legacy\":[]},\"mac-os\":{\"jre-legacy\":[{\"version\":{\"name\":\"8u74-cacert462b08\"},"
                                "\"manifest\":{\"url\":\"https://example.test/runtime.json\",\"sha1\":\"%s\"}}]}}",
                                sha1);
      else
        json = g_strdup_printf ("{\"%s\":{\"java-runtime-fixture\":[{\"version\":{\"name\":\"99.0.1\"},"
                                "\"manifest\":{\"url\":\"https://example.test/runtime.json\",\"sha1\":\"%s\"}}]}}",
                                fixture->platform->mojang, sha1);
      body = json;
    }
  else if (g_str_has_suffix (path, "/99/ga") || g_str_has_suffix (path, "/8/ga"))
    {
      ++fixture->adoptium_requests;
      g_assert_true (fixture->fallback);
      g_assert_cmpstr (g_hash_table_lookup (query, "image_type"), ==, "jre");
      const gchar *arch = fixture->legacy ? "x64" : fixture->platform->arch;
      g_assert_cmpstr (g_hash_table_lookup (query, "architecture"), ==, arch);
      g_autofree gchar *digest = g_compute_checksum_for_bytes (G_CHECKSUM_SHA256, fixture->archive);
      json = g_strdup_printf ("[{\"version_data\":{\"major\":%d,\"security\":1},"
                              "\"binaries\":[{\"os\":\"%s\",\"architecture\":\"%s\",\"image_type\":\"jre\","
                              "\"package\":{\"link\":\"https://example.test/runtime.zip\",\"checksum\":\"%s\"}}]}]",
                              fixture->legacy ? 8 : 99, fixture->platform->os, arch, digest);
      body = json;
    }
  else if (g_str_equal (path, "/runtime.json"))
    body = fixture->manifest;
  else if (g_str_equal (path, "/runtime-bin"))
    body = fixture->script;
  else if (g_str_equal (path, "/runtime.zip"))
    {
      gsize size;
      const gchar *bytes = g_bytes_get_data (fixture->archive, &size);
      soup_server_message_set_status (message, SOUP_STATUS_OK, NULL);
      soup_server_message_set_response (message, "application/zip", SOUP_MEMORY_COPY, bytes, size);
      return;
    }
  else
    g_error ("Unexpected request in launch-time Java test: %s", path);
  soup_server_message_set_status (message, SOUP_STATUS_OK, NULL);
  soup_server_message_set_response (message, "application/octet-stream", SOUP_MEMORY_COPY, body, strlen (body));
}

static void
launch_downloads_java (gconstpointer data)
{
  const gchar *mode = data;
  JavaCatalogFixture fixture = { .platform = mesh_java_runtime_platform (),
                                 .fallback = g_str_has_suffix (mode, "adoptium"),
                                 .legacy = g_str_has_prefix (mode, "intel-") };
  if (!fixture.platform || (!fixture.fallback && !fixture.platform->mojang))
    {
      g_test_skip ("Mojang has no native runtime catalog for this platform");
      return;
    }
  if (fixture.legacy)
    {
      if (g_strcmp0 (fixture.platform->runtime, "mac-os-arm64") != 0)
        {
          g_test_skip ("Intel Java 8 fallback is for Apple Silicon");
          return;
        }
      gchar *argv[] = { "/usr/bin/arch", "-x86_64", "/usr/bin/true", NULL };
      gint status;
      if (!g_spawn_sync (NULL, argv, NULL, G_SPAWN_STDOUT_TO_DEV_NULL | G_SPAWN_STDERR_TO_DEV_NULL,
                         NULL, NULL, NULL, NULL, &status, NULL) ||
          !g_spawn_check_wait_status (status, NULL))
        {
          g_test_skip ("Rosetta is unavailable");
          return;
        }
    }
  g_autoptr (GError) error = NULL;
  g_autoptr (SoupServer) server = soup_server_new (NULL, NULL);
  if (!soup_server_listen_local (server, 0, SOUP_SERVER_LISTEN_IPV4_ONLY, &error))
    {
      g_test_skip (error->message);
      return;
    }
  GSList *uris = soup_server_get_uris (server);
  g_autoptr (GUri) uri = g_uri_ref (uris->data);
  g_slist_free_full (uris, (GDestroyNotify) g_uri_unref);
  fixture.server = uri;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-launch-java-XXXXXX", &error);
  g_assert_no_error (error);
  g_autofree gchar *instances = g_build_filename (root, "instances", NULL);
  g_autofree gchar *groups = g_build_filename (root, "groups.json", NULL);
  put (instances, "fixture/instance.cfg", "InstanceType=OneSix\nJavaPath=/missing/java\nJavaVersion=8\n");
  put (instances, "fixture/mmc-pack.json", "{\"formatVersion\":1,\"components\":[{\"uid\":\"net.minecraft\"}]}");
  gint major = fixture.legacy ? 8 : 99;
  g_autofree gchar *patch = g_strdup_printf ("{\"uid\":\"net.minecraft\",\"name\":\"Minecraft\","
                                             "\"version\":\"fixture\",\"javaVersion\":{\"majorVersion\":%d}}",
                                             major);
  put (instances, "fixture/patches/net.minecraft.json", patch);

  g_autofree gchar *script = g_strdup_printf ("#!/bin/sh\nprintf 'java.version=%s\\nos.arch=%s\\njava.vendor=fixture\\n'\n",
                                              fixture.legacy ? "1.8.0_74" : "99.0.1", fixture.legacy ? "x64" : fixture.platform->arch);
  fixture.script = script;
  g_autofree gchar *sha1 = g_compute_checksum_for_string (G_CHECKSUM_SHA1, script, -1);
  g_autofree gchar *manifest = g_strdup_printf ("{\"files\":{\"bin/java\":{\"type\":\"file\",\"executable\":true,"
                                                "\"downloads\":{\"raw\":{\"url\":\"https://example.test/runtime-bin\","
                                                "\"sha1\":\"%s\",\"size\":%" G_GSIZE_FORMAT "}}}}}",
                                                sha1, strlen (script));
  fixture.manifest = manifest;
  g_autoptr (GBytes) bytes = g_bytes_new_static (script, strlen (script));
  const MeshZipEntry entry = { .name = "bin/java", .contents = bytes };
  g_autofree gchar *zip = g_build_filename (root, "runtime.zip", NULL);
  g_assert_true (mesh_zip_write (zip, &entry, 1, NULL, NULL, NULL, &error));
  g_assert_no_error (error);
  g_autoptr (GFile) archive = g_file_new_for_path (zip);
  g_autoptr (GBytes) archive_bytes = g_file_load_bytes (archive, NULL, NULL, &error);
  g_assert_no_error (error);
  fixture.archive = archive_bytes;
  soup_server_add_handler (server, NULL, java_catalog_response, &fixture, NULL);

  MeshInstanceProvider provider = mesh_minecraft_instance_provider (root, NULL);
  g_autoptr (MeshInstanceList) list = mesh_instance_list_new (NULL, instances, groups, &provider, &error);
  g_assert_no_error (error);
  g_autoptr (MeshInstance) instance = mesh_instance_list_find (list, "fixture");
  g_assert_true (MESH_IS_MINECRAFT_INSTANCE (instance));
  SoupSession *session = mesh_minecraft_instance_session (MESH_MINECRAFT_INSTANCE (instance));
  g_signal_connect (session, "request-queued", G_CALLBACK (route_java_request), &fixture);

  g_autoptr (MeshLaunchTask) launch = mesh_launch_task_new (instance);
  g_autoptr (MeshLaunchStep) selection = mesh_launch_select_java_new (NULL, NULL, MESH_NET_OFFLINE);
  g_assert_true (mesh_launch_task_append (launch, selection));
  run_task (MESH_TASK (launch), MESH_TASK_SUCCEEDED);
  const MeshJavaCheckResult *java = mesh_launch_task_java (launch);
  g_assert_nonnull (java);
  g_assert_cmpint (java->version.major, ==, major);
  if (fixture.legacy && fixture.mojang_requests == 0)
    {
      g_test_skip ("A compatible Java 8 is already installed");
      g_signal_handlers_disconnect_by_data (session, &fixture);
      g_assert_true (mesh_fs_remove (root, &error));
      return;
    }
  g_assert_cmpuint (fixture.mojang_requests, ==, fixture.platform->mojang ? 1 : 0);
  g_assert_cmpuint (fixture.adoptium_requests, ==, fixture.fallback ? 1 : 0);
  g_autofree gchar *log = mesh_log_model_to_text (mesh_instance_launch_log (instance));
  g_assert_nonnull (strstr (log, "Configured Java executable not found: /missing/java"));
  g_assert_nonnull (strstr (log, fixture.legacy ? "(x64) from" : "Downloading Java 99.0.1"));
  g_assert_nonnull (strstr (log, fixture.fallback ? "from Eclipse Adoptium JRE:" : "from Mojang:"));
  if (fixture.fallback && fixture.platform->mojang)
    g_assert_nonnull (strstr (log, "Mojang could not supply a compatible Java runtime:"));
  g_autofree gchar *saved_path = mesh_instance_setting_string (instance, "JavaPath", "");
  g_autofree gchar *saved_version = mesh_instance_setting_string (instance, "JavaVersion", "");
  g_assert_cmpstr (saved_path, ==, "/missing/java");
  g_assert_cmpstr (saved_version, ==, "8");
  g_signal_handlers_disconnect_by_data (session, &fixture);
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}
#endif

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
#ifdef MESH_MINECRAFT_HTTP
  g_test_add_data_func ("/minecraft/java-download/mojang", "mojang", launch_downloads_java);
  g_test_add_data_func ("/minecraft/java-download/adoptium", "adoptium", launch_downloads_java);
  g_test_add_data_func ("/minecraft/java-download/intel-mojang", "intel-mojang", launch_downloads_java);
  g_test_add_data_func ("/minecraft/java-download/intel-adoptium", "intel-adoptium", launch_downloads_java);
#endif
  g_test_add_func ("/minecraft/provider-update-and-launch", instance_paths_and_update);
  g_test_add_func ("/minecraft/legacy-upgrade", upgrade_legacy_instance);
  g_test_add_func ("/minecraft/component-dependencies", resolve_local_dependencies);
  g_test_add_func ("/minecraft/loaders-and-component-order", loaders_and_component_order);
  g_test_add_func ("/minecraft/java-settings-inheritance", java_settings_inheritance);
  g_test_add_func ("/minecraft/qt-instance-settings", qt_instance_settings);
  g_test_add_func ("/minecraft/playtime-persistence", playtime_persistence);
  g_test_add_func ("/minecraft/asset-projection", project_legacy_assets);
  return g_test_run ();
}
