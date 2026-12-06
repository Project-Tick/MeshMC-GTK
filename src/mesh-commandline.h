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

#include <gio/gio.h>

G_BEGIN_DECLS

typedef enum
{
  MESH_FLAGS_GNU,
  MESH_FLAGS_UNIX,
  MESH_FLAGS_WINDOWS
} MeshFlagStyle;

typedef enum
{
  MESH_ARGUMENT_SPACE,
  MESH_ARGUMENT_EQUALS,
  MESH_ARGUMENT_SPACE_OR_EQUALS
} MeshArgumentStyle;

typedef enum
{
  MESH_OPTION_SWITCH,
  MESH_OPTION_VALUE,
  MESH_OPTION_POSITIONAL
} MeshOptionKind;

typedef struct
{
  const gchar *name;
  MeshOptionKind kind;
  gunichar flag;
  gboolean required;
  const gchar *metavar;
  const gchar *documentation;
  GVariant *default_value;
} MeshCommandOption;

typedef struct
{
  const MeshCommandOption *options;
  guint length;
  MeshFlagStyle flag_style;
  MeshArgumentStyle argument_style;
} MeshCommand;

gchar **mesh_command_split (const gchar *text);
gchar *mesh_command_usage (const MeshCommand *command, const gchar *program, gboolean use_flags);
gchar *mesh_command_help (const MeshCommand *command, const gchar *program, gint indent, gboolean use_flags);

/* Return a newly owned string-to-GVariant table. Unset value options have a NULL value. */
GHashTable *mesh_command_parse (const MeshCommand *command, const gchar *const *argv, GError **error);

G_END_DECLS
