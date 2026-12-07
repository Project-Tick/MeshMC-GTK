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

#include "mesh-opsys.h"

static const struct
{
  const gchar *name;
  MeshOpSys family;
  MeshArchitecture architecture;
} systems[] = {
  { "other", MESH_OS_OTHER, MESH_ARCH_UNKNOWN },
  { "windows", MESH_OS_WINDOWS, MESH_ARCH_X86_64 },
  { "freebsd", MESH_OS_FREEBSD, MESH_ARCH_X86_64 },
  { "linux", MESH_OS_LINUX, MESH_ARCH_X86_64 },
  { "osx", MESH_OS_MACOS, MESH_ARCH_X86_64 },
  { "osx-arm64", MESH_OS_MACOS, MESH_ARCH_ARM64 },
  { "linux-arm64", MESH_OS_LINUX, MESH_ARCH_ARM64 },
  { "linux-arm32", MESH_OS_LINUX, MESH_ARCH_ARM32 },
  { "linux-riscv64", MESH_OS_LINUX, MESH_ARCH_RISCV64 },
  { "linux-x86", MESH_OS_LINUX, MESH_ARCH_X86 },
  { "windows-arm64", MESH_OS_WINDOWS, MESH_ARCH_ARM64 },
  { "windows-x86", MESH_OS_WINDOWS, MESH_ARCH_X86 },
};

static const gchar *const architecture_aliases[][7] = {
  { NULL },
  { "x86", "i386", "i486", "i586", "i686", NULL },
  { "amd64", "x86_64", "x64", NULL },
  { "arm", "arm32", "armhf", "armv7", "armv7l", NULL },
  { "aarch64", "arm64", "aarch_64", NULL },
  { "riscv64", NULL },
};

MeshArchitecture
mesh_architecture_from_string (const gchar *name)
{
  for (guint i = 1; name && i < G_N_ELEMENTS (architecture_aliases); ++i)
    if (g_strv_contains (architecture_aliases[i], name))
      return i;
  return MESH_ARCH_UNKNOWN;
}

const gchar *
mesh_architecture_to_string (MeshArchitecture architecture)
{
  return (guint) architecture < G_N_ELEMENTS (architecture_aliases) ? architecture_aliases[architecture][0] : NULL;
}

MeshOpSys
mesh_os_from_string (const gchar *name)
{
  for (guint i = 1; i < G_N_ELEMENTS (systems); ++i)
    if (g_strcmp0 (name, systems[i].name) == 0)
      return i;
  if (name && *name)
    {
      g_auto (GStrv) parts = g_strsplit (name, "-", 2);
      const gchar *family = g_str_equal (parts[0], "macos") ? "osx" : parts[0];
      MeshArchitecture architecture = mesh_architecture_from_string (parts[1]);
      for (guint i = 1; i < G_N_ELEMENTS (systems); ++i)
        if (g_str_equal (systems[systems[i].family].name, family) &&
            (parts[1] ? systems[i].architecture == architecture : systems[i].family == i))
          return i;
    }
  return MESH_OS_OTHER;
}

const gchar *
mesh_os_to_string (MeshOpSys system)
{
  return (guint) system < G_N_ELEMENTS (systems) ? systems[system].name : systems[MESH_OS_OTHER].name;
}

MeshOpSys
mesh_os_family (MeshOpSys system)
{
  return (guint) system < G_N_ELEMENTS (systems) ? systems[system].family : MESH_OS_OTHER;
}

MeshArchitecture
mesh_os_architecture (MeshOpSys system)
{
  return (guint) system < G_N_ELEMENTS (systems) ? systems[system].architecture : MESH_ARCH_UNKNOWN;
}

MeshOpSys
mesh_os_for_architecture (MeshOpSys system, MeshArchitecture architecture)
{
  MeshOpSys family = mesh_os_family (system);
  for (guint i = 1; i < G_N_ELEMENTS (systems); ++i)
    if (systems[i].family == family && systems[i].architecture == architecture)
      return i;
  return MESH_OS_OTHER;
}

MeshOpSys
mesh_os_current (void)
{
#if defined(G_OS_WIN32)
  return MESH_OS_WINDOWS;
#elif defined(__APPLE__)
  return MESH_OS_MACOS;
#elif defined(__FreeBSD__)
  return MESH_OS_FREEBSD;
#elif defined(__linux__)
  return MESH_OS_LINUX;
#else
  return MESH_OS_OTHER;
#endif
}

MeshOpSys
mesh_os_library_system (const gchar *java_architecture)
{
  MeshOpSys system = mesh_os_current ();
  if (java_architecture && *java_architecture && !g_str_has_prefix (java_architecture, "Unknown("))
    return mesh_os_for_architecture (system, mesh_architecture_from_string (java_architecture));
#if defined(__aarch64__) || defined(__arm64__) || defined(_M_ARM64)
  return mesh_os_for_architecture (system, MESH_ARCH_ARM64);
#elif defined(__arm__)
  return mesh_os_for_architecture (system, MESH_ARCH_ARM32);
#elif defined(__riscv) && __riscv_xlen == 64
  return mesh_os_for_architecture (system, MESH_ARCH_RISCV64);
#elif defined(__i386__) || defined(_M_IX86)
  return mesh_os_for_architecture (system, MESH_ARCH_X86);
#else
  return system;
#endif
}
