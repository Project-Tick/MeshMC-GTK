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

#include "mesh-libraries-task.h"

static void
queue_libraries (MeshMinecraftInstance *instance, const GPtrArray *libraries, const gchar *override_directory, GPtrArray *downloads, GPtrArray *missing)
{
  MeshOpSys system = mesh_minecraft_instance_rule_system (instance);
  guint java_bits = mesh_minecraft_instance_java_bits (instance);
  const gchar *directory = mesh_minecraft_instance_path (instance, MESH_MINECRAFT_SHARED_LIBRARIES);
  SoupSession *session = mesh_minecraft_instance_session (instance);
  MeshHttpCache *cache = mesh_minecraft_instance_cache (instance);
  for (guint i = 0; i < libraries->len; ++i)
    mesh_library_queue_downloads (libraries->pdata[i], system, java_bits, directory, override_directory, session, cache, downloads, missing);
}

GPtrArray *
mesh_minecraft_library_downloads (MeshMinecraftInstance *instance, MeshLaunchProfile *profile, GError **error)
{
  MeshLibrary *main_jar = mesh_launch_profile_main_jar (profile);
  if (!main_jar)
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "Minecraft metadata has no main JAR");
      return NULL;
    }
  g_autoptr (GPtrArray) downloads = g_ptr_array_new_with_free_func (g_object_unref);
  g_autoptr (GPtrArray) missing = g_ptr_array_new_with_free_func (g_free);
  const gchar *local = mesh_minecraft_instance_path (instance, MESH_MINECRAFT_LOCAL_LIBRARIES);
  const gchar *jar_mods = mesh_minecraft_instance_path (instance, MESH_MINECRAFT_JAR_MODS);
  queue_libraries (instance, mesh_launch_profile_libraries (profile, MESH_VERSION_LIBRARIES), local, downloads, missing);
  queue_libraries (instance, mesh_launch_profile_natives (profile), local, downloads, missing);
  queue_libraries (instance, mesh_launch_profile_libraries (profile, MESH_VERSION_MAVEN_FILES), local, downloads, missing);
  queue_libraries (instance, mesh_launch_profile_libraries (profile, MESH_VERSION_JAR_MODS), jar_mods, downloads, missing);
  mesh_library_queue_downloads (main_jar, mesh_minecraft_instance_rule_system (instance),
                                mesh_minecraft_instance_java_bits (instance),
                                mesh_minecraft_instance_path (instance, MESH_MINECRAFT_SHARED_LIBRARIES), local,
                                mesh_minecraft_instance_session (instance), mesh_minecraft_instance_cache (instance), downloads, missing);
  if (missing->len)
    {
      g_ptr_array_add (missing, NULL);
      g_autofree gchar *paths = g_strjoinv ("\n", (GStrv) missing->pdata);
      g_set_error (error, G_IO_ERROR, G_IO_ERROR_NOT_FOUND, "Missing Minecraft artifacts without a download URL:\n%s", paths);
      return NULL;
    }
  return g_steal_pointer (&downloads);
}
