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

#include "mesh-version-filter-data.h"

static const MeshFmlLibrary fml_1_3[] = {
  { "argo-2.25.jar", "bb672829fde76cb163004752b86b0484bd0a7f4b" },
  { "guava-12.0.1.jar", "b8e78b9af7bf45900e14c6f958486b6ca682195f" },
  { "asm-all-4.0.jar", "98308890597acb64047f7e896638e0d98753ae82" },
};

static const MeshFmlLibrary fml_1_4[] = {
  { "argo-2.25.jar", "bb672829fde76cb163004752b86b0484bd0a7f4b" },
  { "guava-12.0.1.jar", "b8e78b9af7bf45900e14c6f958486b6ca682195f" },
  { "asm-all-4.0.jar", "98308890597acb64047f7e896638e0d98753ae82" },
  { "bcprov-jdk15on-147.jar", "b6f5d9926b0afbde9f4dbe3db88c5247be7794bb" },
};

static const MeshFmlLibrary fml_1_5[] = {
  { "argo-small-3.2.jar", "58912ea2858d168c50781f956fa5b59f0f7c6b51" },
  { "guava-14.0-rc3.jar", "931ae21fa8014c3ce686aaa621eae565fefb1a6a" },
  { "asm-all-4.1.jar", "054986e962b88d8660ae4566475658469595ef58" },
  { "bcprov-jdk15on-148.jar", "960dea7c9181ba0b17e8bab0c06a43f0a5f04e65" },
  { "deobfuscation_data_1.5.zip", "5f7c142d53776f16304c0bbe10542014abad6af8" },
  { "scala-library.jar", "458d046151ad179c85429ed7420ffb1eaf6ddf85" },
};

static const MeshFmlLibrary fml_1_5_1[] = {
  { "argo-small-3.2.jar", "58912ea2858d168c50781f956fa5b59f0f7c6b51" },
  { "guava-14.0-rc3.jar", "931ae21fa8014c3ce686aaa621eae565fefb1a6a" },
  { "asm-all-4.1.jar", "054986e962b88d8660ae4566475658469595ef58" },
  { "bcprov-jdk15on-148.jar", "960dea7c9181ba0b17e8bab0c06a43f0a5f04e65" },
  { "deobfuscation_data_1.5.1.zip", "22e221a0d89516c1f721d6cab056a7e37471d0a6" },
  { "scala-library.jar", "458d046151ad179c85429ed7420ffb1eaf6ddf85" },
};

static const MeshFmlLibrary fml_1_5_2[] = {
  { "argo-small-3.2.jar", "58912ea2858d168c50781f956fa5b59f0f7c6b51" },
  { "guava-14.0-rc3.jar", "931ae21fa8014c3ce686aaa621eae565fefb1a6a" },
  { "asm-all-4.1.jar", "054986e962b88d8660ae4566475658469595ef58" },
  { "bcprov-jdk15on-148.jar", "960dea7c9181ba0b17e8bab0c06a43f0a5f04e65" },
  { "deobfuscation_data_1.5.2.zip", "446e55cd986582c70fcf12cb27bc00114c5adfd9" },
  { "scala-library.jar", "458d046151ad179c85429ed7420ffb1eaf6ddf85" },
};

const MeshFmlLibrary *
mesh_minecraft_fml_libraries (const gchar *version, gsize *count)
{
  static const struct
  {
    const gchar *version;
    const MeshFmlLibrary *libraries;
    gsize count;
  } versions[] = {
    { "1.3.2", fml_1_3, G_N_ELEMENTS (fml_1_3) },
    { "1.4", fml_1_4, G_N_ELEMENTS (fml_1_4) },
    { "1.4.1", fml_1_4, G_N_ELEMENTS (fml_1_4) },
    { "1.4.2", fml_1_4, G_N_ELEMENTS (fml_1_4) },
    { "1.4.3", fml_1_4, G_N_ELEMENTS (fml_1_4) },
    { "1.4.4", fml_1_4, G_N_ELEMENTS (fml_1_4) },
    { "1.4.5", fml_1_4, G_N_ELEMENTS (fml_1_4) },
    { "1.4.6", fml_1_4, G_N_ELEMENTS (fml_1_4) },
    { "1.4.7", fml_1_4, G_N_ELEMENTS (fml_1_4) },
    { "1.5", fml_1_5, G_N_ELEMENTS (fml_1_5) },
    { "1.5.1", fml_1_5_1, G_N_ELEMENTS (fml_1_5_1) },
    { "1.5.2", fml_1_5_2, G_N_ELEMENTS (fml_1_5_2) },
  };
  for (guint i = 0; i < G_N_ELEMENTS (versions); ++i)
    if (g_strcmp0 (version, versions[i].version) == 0)
      {
        if (count)
          *count = versions[i].count;
        return versions[i].libraries;
      }
  if (count)
    *count = 0;
  return NULL;
}

gboolean
mesh_minecraft_uses_forge_installer (const gchar *version)
{
  return g_strcmp0 (version, "1.5.2") != 0;
}

gboolean
mesh_minecraft_is_lwjgl_library (const MeshGradleSpecifier *coordinate)
{
  g_autofree gchar *prefix = mesh_gradle_specifier_prefix (coordinate);
  static const gchar *const libraries[] = {
    "net.java.jinput:jinput", "net.java.jinput:jinput-platform", "net.java.jutils:jutils",
    "org.lwjgl.lwjgl:lwjgl", "org.lwjgl.lwjgl:lwjgl_util", "org.lwjgl.lwjgl:lwjgl-platform", NULL
  };
  return prefix && g_strv_contains (libraries, prefix);
}

GDateTime *
mesh_minecraft_version_date (MeshMinecraftVersionDate date)
{
  const gchar *const dates[] = {
    [MESH_MINECRAFT_LEGACY_CUTOFF] = "2013-06-25T15:08:56+02:00",
    [MESH_MINECRAFT_JAVA_8] = "2017-03-30T09:32:19+00:00",
    [MESH_MINECRAFT_JAVA_16] = "2021-05-12T11:19:15+00:00",
    [MESH_MINECRAFT_JAVA_17] = "2021-11-16T17:04:48+00:00",
    [MESH_MINECRAFT_JAVA_21] = "2024-04-03T11:49:39+00:00",
    [MESH_MINECRAFT_JAVA_25] = "2025-12-16T12:42:29+00:00",
    [MESH_MINECRAFT_QUICK_PLAY] = "2023-04-05T12:05:17+00:00",
    [MESH_MINECRAFT_LITELOADER_END] = "2017-09-18T08:39:46+00:00",
    [MESH_MINECRAFT_FABRIC_START] = "2019-04-23T14:52:44+00:00",
    [MESH_MINECRAFT_NEOFORGE_START] = "2023-06-12T13:25:51+00:00",
  };
  g_return_val_if_fail ((guint) date < G_N_ELEMENTS (dates), NULL);
  return g_date_time_new_from_iso8601 (dates[date], NULL);
}
