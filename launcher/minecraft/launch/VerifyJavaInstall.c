#include "VerifyJavaInstall.h"

#include "java/JavaVersion.h"
#include "launch/LaunchTask.h"
#include "minecraft/MinecraftInstance.h"
#include "minecraft/VersionFilterData.h"

static void
execute (MeshLaunchStep *step, gpointer data)
{
  (void) data;
  MeshInstance *base = mesh_launch_task_instance (mesh_launch_step_owner (step));
  MeshPackProfile *profile = mesh_minecraft_instance_profile (MESH_MINECRAFT_INSTANCE (base));
  g_autoptr (MeshComponent) minecraft = mesh_pack_profile_lookup (profile, "net.minecraft");
  MeshVersionFile *patch = minecraft ? mesh_component_patch (minecraft) : NULL;
  g_autoptr (GDateTime) released = patch ? mesh_version_file_time (patch, "releaseTime") : NULL;
  g_autofree gchar *version = mesh_instance_setting_string (base, "JavaVersion", "");
  g_auto (MeshJavaVersion) installed = mesh_java_version_parse (version);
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
  gint required = 0;
  for (guint i = 0; released && i < G_N_ELEMENTS (milestones); ++i)
    {
      g_autoptr (GDateTime) threshold = mesh_minecraft_version_date (milestones[i].date);
      if (g_date_time_compare (released, threshold) >= 0)
        {
          required = milestones[i].minimum;
          break;
        }
    }
  if (required && installed.major < required)
    {
      g_autofree gchar *message = g_strdup_printf ("This Minecraft version requires Java %d or newer. The selected version is %s.", required, version);
      mesh_task_fail_message (MESH_TASK (step), message);
      return;
    }
  mesh_task_succeed (MESH_TASK (step));
}

MeshLaunchStep *
mesh_verify_java_install_step_new (void)
{
  const MeshLaunchStepOps ops = { .execute = execute };
  return mesh_launch_step_new (&ops, NULL, NULL);
}
