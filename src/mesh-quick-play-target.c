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

#include "mesh-quick-play-target.h"

#include <string.h>

#include "mesh-strings.h"

struct _MeshQuickPlayTarget
{
  GObject parent;
  gchar *address;
  gchar *world;
  guint16 port;
};

G_DEFINE_TYPE (MeshQuickPlayTarget, mesh_quick_play_target, G_TYPE_OBJECT)

static void
mesh_quick_play_target_finalize (GObject *object)
{
  MeshQuickPlayTarget *target = MESH_QUICK_PLAY_TARGET (object);
  g_free (target->address);
  g_free (target->world);
  G_OBJECT_CLASS (mesh_quick_play_target_parent_class)->finalize (object);
}
static void
mesh_quick_play_target_class_init (MeshQuickPlayTargetClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = mesh_quick_play_target_finalize;
}
static void
mesh_quick_play_target_init (MeshQuickPlayTarget *target)
{
  (void) target;
}

MeshQuickPlayTarget *
mesh_quick_play_multiplayer (const gchar *input)
{
  MeshQuickPlayTarget *target = g_object_new (MESH_TYPE_QUICK_PLAY_TARGET, NULL);
  target->port = MESH_MINECRAFT_DEFAULT_PORT;
  while (g_ascii_isspace (*input))
    ++input;
  const gchar *port = NULL;
  const gchar *bracket = *input == '[' ? strchr (input, ']') : NULL;
  const gchar *colon = strchr (input, ':');
  if (bracket && bracket > input + 1)
    {
      target->address = g_strndup (input + 1, bracket - input - 1);
      const gchar *suffix = bracket + 1;
      while (g_ascii_isspace (*suffix))
        ++suffix;
      if (*suffix == ':')
        port = suffix + 1;
    }
  else if (colon && !strchr (colon + 1, ':'))
    {
      target->address = g_strndup (input, colon - input);
      port = colon + 1;
    }
  else
    target->address = g_strdup (input);
  if (port)
    {
      g_autofree gchar *number = g_strdup (port);
      guint64 value;
      if (g_ascii_string_to_unsigned (g_strstrip (number), 10, 1, G_MAXUINT16, &value, NULL))
        target->port = value;
    }
  g_strstrip (target->address);
  return target;
}

MeshQuickPlayTarget *
mesh_quick_play_singleplayer (const gchar *world)
{
  MeshQuickPlayTarget *target = g_object_new (MESH_TYPE_QUICK_PLAY_TARGET, NULL);
  target->world = g_strdup (world);
  return target;
}

const gchar *
mesh_quick_play_address (MeshQuickPlayTarget *target)
{
  return target->address;
}
guint16
mesh_quick_play_port (MeshQuickPlayTarget *target)
{
  return target->port;
}
const gchar *
mesh_quick_play_world (MeshQuickPlayTarget *target)
{
  return target->world;
}

void
mesh_quick_play_set_address (MeshQuickPlayTarget *target, const gchar *address, guint16 port)
{
  mesh_strings_set (&target->address, address);
  target->port = port;
}
