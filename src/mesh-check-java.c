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

#include "mesh-check-java.h"

#include <stdarg.h>

#include "mesh-download.h"
#include "mesh-file-system.h"
#include "mesh-i18n.h"
#include "mesh-java-checker-job.h"
#include "mesh-java-download-task.h"
#include "mesh-java-utils.h"
#include "mesh-json.h"
#include "mesh-launch-task.h"
#include "mesh-minecraft-instance.h"
#include "mesh-version-filter-data.h"

typedef enum
{
  DOWNLOAD_MOJANG,
  DOWNLOAD_ADOPTIUM_JRE,
  DOWNLOAD_ADOPTIUM_JDK,
  DOWNLOAD_EXHAUSTED,
} DownloadSource;

typedef struct
{
  gchar *jar;
  gchar *binary_directory;
  gchar *managed_root;
  gchar *configured;
  gchar *global_default;
  MeshTask *metadata;
  MeshNetMode mode;
  gint major;
  DownloadSource source;
  gboolean intel_legacy;
} Check;

static void
check_free (gpointer data)
{
  Check *check = data;
  g_free (check->jar);
  g_free (check->binary_directory);
  g_free (check->managed_root);
  g_free (check->configured);
  g_free (check->global_default);
  g_clear_object (&check->metadata);
  g_free (check);
}

static Check *
check_for (MeshLaunchStep *step)
{
  return g_object_get_data (G_OBJECT (step), "mesh-launch-java");
}

static MeshMinecraftInstance *
minecraft_for (MeshLaunchStep *step)
{
  MeshLaunchTask *launch = mesh_launch_step_owner (step);
  MeshInstance *instance = launch ? mesh_launch_task_instance (launch) : NULL;
  return MESH_IS_MINECRAFT_INSTANCE (instance) ? MESH_MINECRAFT_INSTANCE (instance) : NULL;
}

static gboolean
cancelled (MeshLaunchStep *step)
{
  if (g_cancellable_is_cancelled (mesh_task_cancellable (MESH_TASK (step))) || !mesh_launch_step_owner (step))
    {
      mesh_task_aborted (MESH_TASK (step));
      return TRUE;
    }
  return FALSE;
}

static gint
required_major (MeshVersionFile *patch)
{
  JsonObject *document = mesh_version_file_document (patch);
  JsonObject *java = mesh_json_require_object (json_object_get_member (document, "javaVersion"), "javaVersion", NULL);
  gint64 major;
  if (java && mesh_json_require_integer (json_object_get_member (java, "majorVersion"), "majorVersion", 1, G_MAXINT, &major, NULL))
    return major;
  g_autoptr (GDateTime) released = mesh_version_file_time (patch, "releaseTime");
  static const struct
  {
    MeshMinecraftVersionDate date;
    gint minimum;
  } milestones[] = {
    { MESH_MINECRAFT_JAVA_25, 25 },
    { MESH_MINECRAFT_JAVA_21, 21 },
    { MESH_MINECRAFT_JAVA_17, 17 },
    { MESH_MINECRAFT_JAVA_16, 16 },
    { MESH_MINECRAFT_JAVA_8, 8 },
  };
  gint required = 8;
  for (guint i = 0; released && i < G_N_ELEMENTS (milestones); ++i)
    {
      g_autoptr (GDateTime) threshold = mesh_minecraft_version_date (milestones[i].date);
      if (g_date_time_compare (released, threshold) >= 0)
        {
          required = milestones[i].minimum;
          break;
        }
    }

  if (!released)
    {
      const gchar *version = mesh_version_file_string (patch, "version");
      g_auto (GStrv) parts = g_strsplit (version, ".", 3);
      guint64 series, minor, revision = 0;
      const guint length = g_strv_length (parts);
      if (length >= 2 && g_ascii_string_to_unsigned (parts[0], 10, 1, G_MAXINT, &series, NULL) &&
          g_ascii_string_to_unsigned (parts[1], 10, 0, G_MAXINT, &minor, NULL))
        {
          if (length == 3)
            g_ascii_string_to_unsigned (parts[2], 10, 0, G_MAXINT, &revision, NULL);
          if (series >= 26)
            return 25;
          if (series == 1 && (minor >= 21 || (minor == 20 && revision >= 5)))
            return 21;
          if (series == 1 && minor >= 18)
            return 17;
          if (series == 1 && minor == 17)
            return 16;
        }
    }
  return required;
}

static gboolean
compatible (const Check *check, const MeshJavaCheckResult *java)
{
  return java && java->validity == MESH_JAVA_CHECK_VALID && java->version.parseable &&
         (!check->major || java->version.major == check->major);
}

static void java_log (MeshLaunchStep *step, MeshLogLevel level, const gchar *format, ...) G_GNUC_PRINTF (3, 4);

static void
java_log (MeshLaunchStep *step, MeshLogLevel level, const gchar *format, ...)
{
  va_list args;
  va_start (args, format);
  g_autofree gchar *line = g_strdup_vprintf (format, args);
  va_end (args);
  mesh_launch_step_log (step, level, line);
}

static void
selected (MeshLaunchStep *step, MeshJavaCheckResult *java, const gchar *source)
{
  java_log (step, MESH_LOG_LAUNCHER, "Selected Java %s (%s, %s) from %s: %s",
            java->version.text, java->architecture, java->vendor, source, java->path);
  mesh_launch_task_set_java (mesh_launch_step_owner (step), java);
  mesh_task_succeed (MESH_TASK (step));
}

static void
rejected (MeshLaunchStep *step, const gchar *path, const MeshJavaCheckResult *java, const GError *error)
{
  if (java && java->validity == MESH_JAVA_CHECK_VALID && java->version.parseable)
    java_log (step, MESH_LOG_WARNING, "Java at %s is version %s. This instance requires Java %d.",
              path, java->version.text, check_for (step)->major);
  else
    java_log (step, MESH_LOG_WARNING, "Could not verify Java at %s: %s", path,
              error ? error->message : "The executable did not report a valid Java version.");
}

static void
probe (MeshLaunchStep *step, const gchar *path, GAsyncReadyCallback callback)
{
  Check *check = check_for (step);
  const MeshJavaCheckOptions options = { .path = path, .checker_jar = check->jar, .launcher_binary_directory = check->binary_directory };
  mesh_java_check_async (&options, mesh_task_cancellable (MESH_TASK (step)), callback, g_object_ref (step));
}

static void
no_java (MeshLaunchStep *step)
{
  const Check *check = check_for (step);
  g_autofree gchar *message = check->major ? g_strdup_printf (_ ("No compatible Java %d runtime could be installed. Check the launch log for details."), check->major) : g_strdup (_ ("No compatible Java runtime was found."));
  mesh_task_fail_message (MESH_TASK (step), message);
}

#ifdef MESH_MINECRAFT_HTTP
static void fetch_runtime (MeshLaunchStep *step);

static const gchar *const download_sources[] = { "Mojang", "Eclipse Adoptium JRE", "Eclipse Adoptium JDK" };

static gboolean
can_run_intel_java (void)
{
#if defined(__APPLE__) && defined(__aarch64__)
  gchar *argv[] = { "/usr/bin/arch", "-x86_64", "/usr/bin/true", NULL };
  gint status;
  return g_spawn_sync (NULL, argv, NULL, G_SPAWN_STDOUT_TO_DEV_NULL | G_SPAWN_STDERR_TO_DEV_NULL,
                       NULL, NULL, NULL, NULL, &status, NULL) &&
         g_spawn_check_wait_status (status, NULL);
#else
  return FALSE;
#endif
}

static void
next_provider (MeshLaunchStep *step, const gchar *reason)
{
  Check *check = check_for (step);
  java_log (step, MESH_LOG_WARNING, "%s could not supply a compatible Java runtime: %s",
            download_sources[check->source], reason);
  ++check->source;
  fetch_runtime (step);
}

static void
downloaded_java_checked (GObject *object, GAsyncResult *result, gpointer data)
{
  (void) object;
  g_autoptr (MeshLaunchStep) step = data;
  g_autoptr (GError) error = NULL;
  g_autoptr (MeshJavaCheckResult) java = mesh_java_check_finish (result, &error);
  if (cancelled (step))
    return;
  if (compatible (check_for (step), java))
    selected (step, g_steal_pointer (&java), download_sources[check_for (step)->source]);
  else
    next_provider (step, error ? error->message : "The downloaded Java runtime did not pass the compatibility check.");
}

static void
download_progress (MeshJavaDownloadStage stage, guint index, MeshNetPartState state, guint64 received, gint64 total, gpointer data)
{
  (void) stage;
  (void) index;
  (void) state;
  mesh_task_set_progress (data, MIN (received, (guint64) G_MAXINT64), total);
}

static void
installed (GObject *object, GAsyncResult *result, gpointer data)
{
  (void) object;
  g_autoptr (MeshLaunchStep) step = data;
  g_autoptr (GError) error = NULL;
  g_autofree gchar *path = mesh_java_download_finish (result, &error);
  if (cancelled (step))
    return;
  if (path)
    {
      java_log (step, MESH_LOG_LAUNCHER, "Installed Java at %s. Verifying the executable.", path);
      probe (step, path, downloaded_java_checked);
    }
  else
    next_provider (step, error ? error->message : "Installation failed.");
}

static void
catalog_loaded (GObject *object, GAsyncResult *result, gpointer data)
{
  g_autoptr (MeshLaunchStep) step = data;
  Check *check = check_for (step);
  g_autoptr (GError) error = NULL;
  g_autoptr (MeshNetResponse) response = mesh_net_action_run_finish (MESH_NET_ACTION (object), result, &error);
  if (cancelled (step))
    return;

  const MeshJavaPlatform *platform = mesh_java_runtime_platform ();
  g_autoptr (JsonNode) root = response ? mesh_json_parse (response->body, TRUE, &error) : NULL;
  g_autoptr (GPtrArray) runtimes = NULL;
  if (root && check->source == DOWNLOAD_MOJANG)
    runtimes = check->intel_legacy ? mesh_java_runtime_parse_mojang_catalog (root, platform->mojang, &error)
                                   : mesh_java_runtime_parse_mojang (root, platform->mojang, &error);
  else if (root)
    {
      JsonArray *releases = mesh_json_require_array (root, "Java releases", &error);
      if (releases)
        runtimes = mesh_java_runtime_parse_release_builds (releases, check->major, platform->os,
                                                           check->intel_legacy ? "x64" : platform->arch, FALSE);
    }
  const MeshJavaRuntime *candidate = NULL;
  for (guint i = 0; runtimes && i < runtimes->len; ++i)
    {
      const MeshJavaRuntime *runtime = runtimes->pdata[i];
      if (runtime->version.major != check->major)
        continue;
      if (!candidate || (g_str_has_suffix (candidate->name, "-snapshot") && !g_str_has_suffix (runtime->name, "-snapshot")))
        candidate = runtime;
      if (check->source != DOWNLOAD_MOJANG)
        break;
    }
  if (!candidate)
    {
      next_provider (step, error ? error->message : "No compatible build in the Java provider catalog.");
      return;
    }

  g_autofree gchar *version = mesh_java_runtime_format_version (&candidate->version);
  g_autofree gchar *folder = g_strconcat (candidate->name, "-", version, NULL);
  g_autofree gchar *destination = g_build_filename (check->managed_root, candidate->vendor, folder, NULL);
  gboolean intel = check->source == DOWNLOAD_MOJANG ? g_str_equal (candidate->runtime_os, "mac-os-x64") : check->intel_legacy;
  java_log (step, MESH_LOG_LAUNCHER, "Downloading Java %s (%s) from %s.", version, intel ? "x64" : platform->arch,
            download_sources[check->source]);
  mesh_task_set_status (MESH_TASK (step), _ ("Downloading Java…"));
  mesh_java_download_async (mesh_minecraft_instance_session (minecraft_for (step)), candidate, destination,
                            mesh_task_cancellable (MESH_TASK (step)), download_progress, step, installed, g_object_ref (step));
}

static void
fetch_runtime (MeshLaunchStep *step)
{
  if (cancelled (step))
    return;
  Check *check = check_for (step);
  const MeshJavaPlatform *platform = mesh_java_runtime_platform ();
  MeshMinecraftInstance *minecraft = minecraft_for (step);
  if (!check->major || !minecraft || !platform || check->source == DOWNLOAD_EXHAUSTED)
    {
      no_java (step);
      return;
    }
  if (check->source == DOWNLOAD_MOJANG && !platform->mojang)
    {
      java_log (step, MESH_LOG_LAUNCHER, "Mojang has no Java catalog for %s.", platform->runtime);
      check->source = DOWNLOAD_ADOPTIUM_JRE;
    }
  MeshJavaPlatform release_platform = *platform;
  if (check->intel_legacy)
    release_platform.arch = "x64";
  java_log (step, MESH_LOG_LAUNCHER, "Checking %s for Java %d (%s).", download_sources[check->source], check->major,
            check->source == DOWNLOAD_MOJANG ? platform->runtime : release_platform.arch);
  g_autofree gchar *uri = check->source == DOWNLOAD_MOJANG ? g_strdup (MESH_JAVA_MOJANG_CATALOG)
                                                           : mesh_java_runtime_release_uri (&release_platform, FALSE, check->major,
                                                                                            check->source == DOWNLOAD_ADOPTIUM_JRE ? "jre" : "jdk", 10, 0);
  mesh_task_set_status (MESH_TASK (step), _ ("Finding a Java download…"));
  const MeshDownloadOptions options = {
    .uri = uri,
    .validation = { .has_maximum_size = TRUE, .maximum_size = 8 * 1024 * 1024 },
    .stall_timeout_ms = 15000,
  };
  g_autoptr (MeshNetAction) action = mesh_download_new (mesh_minecraft_instance_session (minecraft), &options);
  mesh_net_action_run_async (action, mesh_task_cancellable (MESH_TASK (step)), NULL, NULL, catalog_loaded, g_object_ref (step));
}
#endif

static void
scanned (GObject *object, GAsyncResult *result, gpointer data)
{
  (void) object;
  g_autoptr (MeshLaunchStep) step = data;
  Check *check = check_for (step);
  g_autoptr (GError) error = NULL;
  g_autoptr (GPtrArray) found = mesh_java_probe_finish (result, &error);
  if (cancelled (step))
    return;
  const MeshJavaPlatform *platform = mesh_java_runtime_platform ();
  guint best = 0;
  gboolean best_is_native = FALSE;
  MeshJavaCheckResult *candidate = NULL;
  for (guint i = 0; found && i < found->len; ++i)
    {
      MeshJavaCheckResult *java = found->pdata[i];
      if (!compatible (check, java))
        continue;
      gboolean native = platform && mesh_architecture_from_string (java->architecture) == mesh_architecture_from_string (platform->arch);
      if (!candidate || (native && !best_is_native) ||
          (native == best_is_native && mesh_java_version_compare (&java->version, &candidate->version) > 0))
        {
          best = i;
          best_is_native = native;
          candidate = java;
        }
    }
  if (candidate)
    {
      selected (step, g_ptr_array_steal_index (found, best), "installed Java scan");
      return;
    }
  if (error)
    java_log (step, MESH_LOG_WARNING, "Java scan failed: %s", error->message);
  else
    java_log (step, MESH_LOG_LAUNCHER, "No compatible Java runtime found among %u installed candidates.", found ? found->len : 0);
#ifdef MESH_MINECRAFT_HTTP
  check->intel_legacy = FALSE;
  if (platform && check->major == 8 && g_str_equal (platform->runtime, "mac-os-arm64"))
    {
      check->intel_legacy = can_run_intel_java ();
      if (check->intel_legacy)
        java_log (step, MESH_LOG_LAUNCHER, "Rosetta is available. Intel Java 8 can be used on this Mac.");
      else
        java_log (step, MESH_LOG_WARNING, "Intel Java 8 requires Rosetta on this Mac. Rosetta is unavailable.");
    }
  check->source = DOWNLOAD_MOJANG;
  fetch_runtime (step);
#else
  no_java (step);
#endif
}

static void
scan (MeshLaunchStep *step)
{
  Check *check = check_for (step);
  g_auto (GStrv) paths = mesh_java_find_paths (check->managed_root);
  g_autoptr (GPtrArray) candidates = g_ptr_array_new ();
  for (guint i = 0; paths[i]; ++i)
    if (g_strcmp0 (paths[i], check->configured) != 0 && g_strcmp0 (paths[i], check->global_default) != 0)
      g_ptr_array_add (candidates, paths[i]);
  g_ptr_array_add (candidates, NULL);
  java_log (step, MESH_LOG_LAUNCHER, "Scanning %u installed Java candidates.", candidates->len - 1);
  const MeshJavaCheckOptions options = { .checker_jar = check->jar, .launcher_binary_directory = check->binary_directory };
  mesh_task_set_status (MESH_TASK (step), _ ("Looking for installed Java runtimes…"));
  mesh_java_probe_async ((const gchar *const *) candidates->pdata, &options, mesh_task_cancellable (MESH_TASK (step)),
                         NULL, NULL, scanned, g_object_ref (step));
}

static void
default_checked (GObject *object, GAsyncResult *result, gpointer data)
{
  (void) object;
  g_autoptr (MeshLaunchStep) step = data;
  g_autoptr (GError) error = NULL;
  g_autoptr (MeshJavaCheckResult) java = mesh_java_check_finish (result, &error);
  if (cancelled (step))
    return;
  if (compatible (check_for (step), java))
    selected (step, g_steal_pointer (&java), "the global Java setting");
  else
    {
      rejected (step, check_for (step)->global_default, java, error);
      scan (step);
    }
}

static void
probe_default (MeshLaunchStep *step)
{
  const gchar *path = check_for (step)->global_default;
  java_log (step, MESH_LOG_LAUNCHER, "Checking global Java: %s", path);
  probe (step, path, default_checked);
}

static void
configured_checked (GObject *object, GAsyncResult *result, gpointer data)
{
  (void) object;
  g_autoptr (MeshLaunchStep) step = data;
  g_autoptr (GError) error = NULL;
  g_autoptr (MeshJavaCheckResult) java = mesh_java_check_finish (result, &error);
  if (cancelled (step))
    return;
  Check *check = check_for (step);
  if (compatible (check, java))
    selected (step, g_steal_pointer (&java), "the configured Java setting");
  else
    {
      rejected (step, check->configured, java, error);
      if (check->global_default && g_strcmp0 (check->configured, check->global_default) != 0)
        probe_default (step);
      else
        scan (step);
    }
}

static void
select_java (MeshLaunchStep *step)
{
  Check *check = check_for (step);
  MeshInstance *instance = mesh_launch_task_instance (mesh_launch_step_owner (step));
  g_autofree gchar *configured = mesh_instance_setting_string (instance, "JavaPath", "");
  check->configured = mesh_fs_resolve_executable (configured);
  MeshMinecraftInstance *minecraft = minecraft_for (step);
  if (minecraft)
    {
      check->managed_root = mesh_minecraft_instance_java_directory (minecraft);
      g_autofree gchar *path = mesh_minecraft_instance_default_java (minecraft);
      check->global_default = path ? mesh_fs_resolve_executable (path) : NULL;
      if (path && *path && !check->global_default && g_strcmp0 (path, configured) != 0)
        java_log (step, MESH_LOG_WARNING, "Global Java executable not found: %s", path);
    }
  if (check->major)
    java_log (step, MESH_LOG_LAUNCHER, "Minecraft requires Java %d.", check->major);
  mesh_task_set_status (MESH_TASK (step), _ ("Checking the selected Java runtime…"));
  if (check->configured)
    {
      java_log (step, MESH_LOG_LAUNCHER, "Checking configured Java: %s", check->configured);
      probe (step, check->configured, configured_checked);
      return;
    }
  if (*configured)
    java_log (step, MESH_LOG_WARNING, "Configured Java executable not found: %s", configured);
  else
    java_log (step, MESH_LOG_LAUNCHER, "No Java executable configured.");
  if (check->global_default)
    probe_default (step);
  else
    scan (step);
}

static MeshVersionFile *
minecraft_patch (MeshMinecraftInstance *minecraft)
{
  g_autoptr (MeshComponent) component = mesh_pack_profile_lookup (mesh_minecraft_instance_profile (minecraft), "net.minecraft");
  return component ? mesh_component_patch (component) : NULL;
}

static void
metadata_loaded (MeshTask *metadata, MeshLaunchStep *step)
{
  if (cancelled (step))
    return;
  if (mesh_task_state (metadata) != MESH_TASK_SUCCEEDED)
    {
      mesh_task_fail (MESH_TASK (step), mesh_task_error (metadata));
      return;
    }
  MeshVersionFile *patch = minecraft_patch (minecraft_for (step));
  if (!patch)
    {
      mesh_task_fail_message (MESH_TASK (step), _ ("Minecraft metadata is missing."));
      return;
    }
  check_for (step)->major = required_major (patch);
  select_java (step);
}

static void
run (MeshLaunchStep *step, gpointer data)
{
  Check *check = data;
  g_clear_pointer (&check->configured, g_free);
  g_clear_pointer (&check->global_default, g_free);
  g_clear_pointer (&check->managed_root, g_free);
  g_clear_object (&check->metadata);
  MeshMinecraftInstance *minecraft = minecraft_for (step);
  if (!minecraft)
    {
      select_java (step);
      return;
    }
  MeshVersionFile *patch = minecraft_patch (minecraft);
  if (patch)
    {
      check->major = required_major (patch);
      select_java (step);
      return;
    }

  mesh_task_set_status (MESH_TASK (step), _ ("Loading Minecraft metadata…"));
  java_log (step, MESH_LOG_LAUNCHER, "Loading Minecraft metadata to determine the required Java version.");
  MeshPackProfile *profile = mesh_minecraft_instance_profile (minecraft);
  check->metadata = mesh_pack_profile_create_update (profile, check->mode, check->mode == MESH_NET_ONLINE);
  g_signal_connect_object (check->metadata, "finished", G_CALLBACK (metadata_loaded), step, 0);
  if (!mesh_task_start (check->metadata))
    mesh_task_fail_message (MESH_TASK (step), _ ("Could not load Minecraft metadata."));
}

static gboolean
abort_step (MeshLaunchStep *step, gpointer data)
{
  Check *check = data;
  g_cancellable_cancel (mesh_task_cancellable (MESH_TASK (step)));
  if (check->metadata && mesh_task_state (check->metadata) == MESH_TASK_RUNNING)
    mesh_task_abort (check->metadata);
  return TRUE;
}

MeshLaunchStep *
mesh_launch_check_java_new (const gchar *checker_jar, const gchar *binary_directory)
{
  return mesh_launch_select_java_new (checker_jar, binary_directory, MESH_NET_OFFLINE);
}

MeshLaunchStep *
mesh_launch_select_java_new (const gchar *checker_jar, const gchar *binary_directory, MeshNetMode mode)
{
  Check *check = g_new0 (Check, 1);
  check->jar = g_strdup (checker_jar);
  check->binary_directory = g_strdup (binary_directory);
  check->mode = mode;
  const MeshLaunchStepOps ops = { .execute = run, .abort = abort_step };
  MeshLaunchStep *step = mesh_launch_step_new (&ops, check, check_free);
  g_object_set_data (G_OBJECT (step), "mesh-launch-java", check);
  return step;
}
