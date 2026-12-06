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

#include "mesh-fml-libraries-task.h"
#include "mesh-config.h"

#include "mesh-version-filter-data.h"

void
mesh_minecraft_queue_fml (MeshMinecraftInstance *instance, MeshLaunchProfile *profile, GPtrArray *downloads)
{
  if (!mesh_launch_profile_has_trait (profile, "legacyFML"))
    return;
  g_autoptr (MeshComponent) forge = mesh_pack_profile_lookup (mesh_minecraft_instance_profile (instance), "net.minecraftforge");
  if (!forge || !mesh_component_enabled (forge))
    return;
  gsize count;
  const MeshFmlLibrary *libraries = mesh_minecraft_fml_libraries (mesh_launch_profile_string (profile, "version"), &count);
  const gchar *directory = mesh_minecraft_instance_path (instance, MESH_MINECRAFT_FML_LIBRARIES);
  for (gsize i = 0; i < count; ++i)
    {
      const MeshFmlLibrary *library = &libraries[i];
      g_autofree gchar *path = g_build_filename (directory, library->filename, NULL);
      if (g_file_test (path, G_FILE_TEST_IS_REGULAR))
        continue;
      g_autofree gchar *uri = g_strconcat (mesh_build_config.fmllibs_base_url, library->filename, NULL);
      MeshDownloadOptions options = {
        .uri = uri,
        .destination = path,
        .validation = { .algorithm = G_CHECKSUM_SHA1, .expected_digest = library->checksum },
      };
      g_ptr_array_add (downloads, mesh_download_new (mesh_minecraft_instance_session (instance), &options));
    }
}
