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
  MESH_LOG_UNKNOWN,
  MESH_LOG_STDOUT,
  MESH_LOG_STDERR,
  MESH_LOG_LAUNCHER,
  MESH_LOG_DEBUG,
  MESH_LOG_INFO,
  MESH_LOG_MESSAGE,
  MESH_LOG_WARNING,
  MESH_LOG_ERROR,
  MESH_LOG_FATAL
} MeshLogLevel;

MeshLogLevel mesh_log_level (const gchar *name, gsize length);

/* Report the byte length of a complete marker, including unknown levels. */
MeshLogLevel mesh_log_level_from_line (const gchar *line, gsize length, gsize *prefix_length);

G_END_DECLS
