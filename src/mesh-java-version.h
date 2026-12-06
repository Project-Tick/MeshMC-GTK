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

typedef struct
{
  gchar *text;
  gchar *prerelease;
  gint major;
  gint minor;
  gint security;
  gboolean parseable;
} MeshJavaVersion;

MeshJavaVersion mesh_java_version_parse (const gchar *text);
void mesh_java_version_clear (MeshJavaVersion *version);
gboolean mesh_java_version_requires_permgen (const MeshJavaVersion *version);
gint mesh_java_version_compare (const MeshJavaVersion *left, const MeshJavaVersion *right);

G_DEFINE_AUTO_CLEANUP_CLEAR_FUNC (MeshJavaVersion, mesh_java_version_clear)

G_END_DECLS
