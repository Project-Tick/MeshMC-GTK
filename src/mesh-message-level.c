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

#include "mesh-message-level.h"

#include <string.h>

MeshLogLevel
mesh_log_level (const gchar *name, gsize length)
{
  static const struct
  {
    const char *name;
    MeshLogLevel level;
  } levels[] = {
    { "Launcher", MESH_LOG_LAUNCHER },
    { "Debug", MESH_LOG_DEBUG },
    { "Info", MESH_LOG_INFO },
    { "Message", MESH_LOG_MESSAGE },
    { "Warning", MESH_LOG_WARNING },
    { "Error", MESH_LOG_ERROR },
    { "Fatal", MESH_LOG_FATAL },
  };

  for (gsize i = 0; i < G_N_ELEMENTS (levels); ++i)
    {
      if (strlen (levels[i].name) == length && memcmp (name, levels[i].name, length) == 0)
        return levels[i].level;
    }
  return MESH_LOG_UNKNOWN;
}

MeshLogLevel
mesh_log_level_from_line (const gchar *line, gsize length, gsize *prefix_length)
{
  *prefix_length = 0;
  if (length < 5 || memcmp (line, "!![", 3) != 0)
    return MESH_LOG_UNKNOWN;

  for (gsize i = 3; i < length - 1; ++i)
    {
      if (line[i] == ']' && line[i + 1] == '!')
        {
          *prefix_length = i + 2;
          return mesh_log_level (line + 3, i - 3);
        }
    }
  return MESH_LOG_UNKNOWN;
}
