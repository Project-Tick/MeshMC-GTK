#include "mesh-extract-natives.h"

#include "mesh-zip.h"
#include "mesh-java-version.h"
#include "mesh-launch-task.h"
#include "mesh-minecraft-instance.h"

typedef struct
{
  const GPtrArray *excluded;
  gboolean openal;
  gboolean glfw;
} NativeFilter;

static gboolean
exclude_native (const gchar *relative, gpointer data)
{
  const NativeFilter *filter = data;
  for (guint i = 0; i < filter->excluded->len; ++i)
    if (g_str_has_prefix (relative, filter->excluded->pdata[i]))
      return TRUE;
  g_autofree gchar *lower = g_ascii_strdown (relative, -1);
  return (filter->openal && strstr (lower, "openal")) || (filter->glfw && strstr (lower, "glfw"));
}

static gboolean
adjust_suffix (GPtrArray *files, GError **error)
{
  for (guint i = 0; i < files->len; ++i)
    {
      const gchar *path = files->pdata[i];
      if (!g_str_has_suffix (path, ".jnilib"))
        continue;
      g_autofree gchar *base = g_strndup (path, strlen (path) - 7);
      g_autofree gchar *next = g_strconcat (base, ".dylib", NULL);
      g_autoptr (GFile) from = g_file_new_for_path (path);
      g_autoptr (GFile) to = g_file_new_for_path (next);
      if (!g_file_move (from, to, G_FILE_COPY_OVERWRITE, NULL, NULL, NULL, error))
        return FALSE;
    }
  return TRUE;
}

static void
execute (MeshLaunchStep *step, gpointer data)
{
  gboolean *created = data;
  MeshInstance *base = mesh_launch_task_instance (mesh_launch_step_owner (step));
  MeshMinecraftInstance *instance = MESH_MINECRAFT_INSTANCE (base);
  g_autoptr (GError) error = NULL;
  g_autoptr (MeshLaunchProfile) profile = mesh_minecraft_instance_build_profile (instance, &error);
  if (!profile)
    {
      mesh_task_fail (MESH_TASK (step), error);
      return;
    }
  const gchar *target = mesh_minecraft_instance_path (instance, MESH_MINECRAFT_NATIVES);
  const gchar *shared = mesh_minecraft_instance_path (instance, MESH_MINECRAFT_SHARED_LIBRARIES);
  const gchar *override = mesh_minecraft_instance_path (instance, MESH_MINECRAFT_LOCAL_LIBRARIES);
  const MeshOpSys system = mesh_minecraft_instance_rule_system (instance);
  const guint java_bits = mesh_minecraft_instance_java_bits (instance);
  g_autofree gchar *java_text = mesh_instance_setting_string (base, "JavaVersion", "");
  g_auto (MeshJavaVersion) java = mesh_java_version_parse (java_text);
  const GPtrArray *sources = mesh_launch_profile_natives (profile);
  if (sources->len && !mesh_fs_ensure_directory (target, &error))
    {
      mesh_task_fail (MESH_TASK (step), error);
      return;
    }
  *created = sources->len != 0;
  for (guint i = 0; i < sources->len; ++i)
    {
      MeshLibrary *library = sources->pdata[i];
      NativeFilter filter = {
        .excluded = mesh_library_extract_excludes (library),
        .openal = mesh_instance_setting_boolean (base, "UseNativeOpenAL"),
        .glfw = mesh_instance_setting_boolean (base, "UseNativeGLFW"),
      };
      g_autoptr (GPtrArray) paths = mesh_library_files (library, system, shared, override);
      for (guint j = 0; j < paths->len; ++j)
        {
          const MeshLibraryFile *file = paths->pdata[j];
          if (file->architecture_bits && file->architecture_bits != java_bits)
            continue;
          g_autoptr (GPtrArray) extracted = mesh_zip_extract_filtered (file->path, "", target, -1, mesh_task_cancellable (MESH_TASK (step)),
                                                                       NULL, NULL, exclude_native, &filter, &error);
          if (!extracted || (java.major >= 8 && !adjust_suffix (extracted, &error)))
            {
              g_prefix_error (&error, "%s: ", file->path);
              mesh_task_fail (MESH_TASK (step), error);
              return;
            }
        }
    }
  mesh_task_succeed (MESH_TASK (step));
}

static void
cleanup (MeshLaunchStep *step, gpointer data)
{
  gboolean *created = data;
  if (*created)
    {
      MeshMinecraftInstance *instance = MESH_MINECRAFT_INSTANCE (mesh_launch_task_instance (mesh_launch_step_owner (step)));
      mesh_fs_remove (mesh_minecraft_instance_path (instance, MESH_MINECRAFT_NATIVES), NULL);
      *created = FALSE;
    }
}

MeshLaunchStep *
mesh_extract_natives_step_new (void)
{
  const MeshLaunchStepOps ops = { .execute = execute, .cleanup = cleanup };
  return mesh_launch_step_new (&ops, g_new0 (gboolean, 1), g_free);
}
