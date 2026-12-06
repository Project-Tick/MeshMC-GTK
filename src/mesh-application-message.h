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

typedef struct
{
  gchar *command;
  GHashTable *args;
} MeshApplicationMessage;

MeshApplicationMessage *mesh_application_message_new (const gchar *command);
void mesh_application_message_set_arg (MeshApplicationMessage *message, const gchar *key, const gchar *value);
const gchar *mesh_application_message_get_arg (const MeshApplicationMessage *message, const gchar *key);
GBytes *mesh_application_message_serialize (const MeshApplicationMessage *message, GError **error);
MeshApplicationMessage *mesh_application_message_parse (GBytes *bytes, GError **error);
void mesh_application_message_free (MeshApplicationMessage *message);

G_DEFINE_AUTOPTR_CLEANUP_FUNC (MeshApplicationMessage, mesh_application_message_free)

G_END_DECLS
