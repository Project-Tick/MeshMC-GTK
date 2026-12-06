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

#include "mesh-application-message.h"
#include "mesh-json.h"

MeshApplicationMessage *
mesh_application_message_new (const gchar *command)
{
  MeshApplicationMessage *message = g_new (MeshApplicationMessage, 1);
  message->command = g_strdup (command ? command : "");
  message->args = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, g_free);
  return message;
}

void
mesh_application_message_set_arg (MeshApplicationMessage *message, const gchar *key, const gchar *value)
{
  g_hash_table_replace (message->args, g_strdup (key), g_strdup (value ? value : ""));
}

const gchar *
mesh_application_message_get_arg (const MeshApplicationMessage *message, const gchar *key)
{
  return g_hash_table_lookup (message->args, key);
}

GBytes *
mesh_application_message_serialize (const MeshApplicationMessage *message, GError **error)
{
  JsonObject *args = json_object_new ();
  GHashTableIter iter;
  gpointer key, value;
  g_hash_table_iter_init (&iter, message->args);
  while (g_hash_table_iter_next (&iter, &key, &value))
    json_object_set_string_member (args, key, value);

  JsonObject *root = json_object_new ();
  json_object_set_string_member (root, "command", message->command);
  json_object_set_object_member (root, "args", args);
  g_autoptr (JsonNode) node = json_node_new (JSON_NODE_OBJECT);
  json_node_take_object (node, root);
  return mesh_json_to_binary (node, error);
}

MeshApplicationMessage *
mesh_application_message_parse (GBytes *bytes, GError **error)
{
  g_autoptr (JsonNode) node = mesh_json_parse (bytes, FALSE, error);
  JsonObject *root = node ? mesh_json_require_object (node, "Application message", error) : NULL;
  if (!root)
    return NULL;

  MeshApplicationMessage *message = mesh_application_message_new (
      json_object_get_string_member_with_default (root, "command", ""));
  JsonNode *args = json_object_get_member (root, "args");
  if (!args || !JSON_NODE_HOLDS_OBJECT (args))
    return message;

  JsonObjectIter iter;
  json_object_iter_init (&iter, json_node_get_object (args));
  const gchar *key;
  JsonNode *value;
  while (json_object_iter_next (&iter, &key, &value))
    mesh_application_message_set_arg (message, key, mesh_json_require_string (value, key, NULL));
  return message;
}

void
mesh_application_message_free (MeshApplicationMessage *message)
{
  if (!message)
    return;
  g_free (message->command);
  g_hash_table_unref (message->args);
  g_free (message);
}
