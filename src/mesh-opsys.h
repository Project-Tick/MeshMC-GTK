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

#pragma once
#include <glib.h>

G_BEGIN_DECLS

typedef enum
{
  MESH_OS_OTHER,
  MESH_OS_WINDOWS,
  MESH_OS_FREEBSD,
  MESH_OS_LINUX,
  MESH_OS_MACOS,
  MESH_OS_MACOS_ARM64,
  MESH_OS_LINUX_ARM64,
  MESH_OS_LINUX_ARM32,
  MESH_OS_LINUX_RISCV64,
  MESH_OS_LINUX_X86,
  MESH_OS_WINDOWS_ARM64,
  MESH_OS_WINDOWS_X86
} MeshOpSys;

typedef enum
{
  MESH_ARCH_UNKNOWN,
  MESH_ARCH_X86,
  MESH_ARCH_X86_64,
  MESH_ARCH_ARM32,
  MESH_ARCH_ARM64,
  MESH_ARCH_RISCV64
} MeshArchitecture;

MeshOpSys mesh_os_from_string (const gchar *name);
const gchar *mesh_os_to_string (MeshOpSys system);
MeshOpSys mesh_os_family (MeshOpSys system);
MeshArchitecture mesh_os_architecture (MeshOpSys system);
MeshArchitecture mesh_architecture_from_string (const gchar *name);
const gchar *mesh_architecture_to_string (MeshArchitecture architecture);
MeshOpSys mesh_os_current (void);
MeshOpSys mesh_os_for_architecture (MeshOpSys system, MeshArchitecture architecture);
MeshOpSys mesh_os_library_system (const gchar *java_architecture);

G_END_DECLS
