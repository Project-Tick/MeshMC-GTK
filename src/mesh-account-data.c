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

#include "mesh-account-data.h"

JsonObject *
mesh_account_data_copy (JsonObject *data)
{
  JsonObject *copy = json_object_new ();
  if (!data)
    return copy;
  JsonObjectIter iter;
  const gchar *key;
  JsonNode *value;
  json_object_iter_init (&iter, data);
  while (json_object_iter_next (&iter, &key, &value))
    json_object_set_member (copy, key, json_node_copy (value));
  return copy;
}

const gchar *
mesh_account_json_string (JsonObject *object, const gchar *field)
{
  const gchar *text = object ? mesh_json_require_string (json_object_get_member (object, field), field, NULL) : NULL;
  return text ? text : "";
}

JsonObject *
mesh_account_json_object (JsonObject *object, const gchar *field)
{
  return object ? mesh_json_require_object (json_object_get_member (object, field), field, NULL) : NULL;
}

JsonObject *
mesh_account_data_read (JsonObject *record, GError **error)
{
  if (g_strcmp0 (mesh_account_json_string (record, "type"), "MSA"))
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "Invalid Microsoft account record");
      return NULL;
    }
  return mesh_account_data_copy (record);
}

const gchar *
mesh_account_data_token (JsonObject *record, const gchar *kind)
{
  return mesh_account_json_string (mesh_account_json_object (record, kind), "token");
}

JsonObject *
mesh_account_data_token_extra (JsonObject *record, const gchar *kind)
{
  return mesh_account_json_object (mesh_account_json_object (record, kind), "extra");
}

void
mesh_account_data_put_token (JsonObject *record, const gchar *kind, const gchar *token, const gchar *refresh, gint64 issued, gint64 expires, JsonObject *extra)
{
  JsonObject *entry = json_object_new ();
  mesh_json_write_string (entry, "token", token);
  mesh_json_write_string (entry, "refresh_token", refresh);
  if (issued > 0)
    json_object_set_int_member (entry, "iat", issued);
  if (expires > 0)
    json_object_set_int_member (entry, "exp", expires);
  if (extra)
    json_object_set_object_member (entry, "extra", json_object_ref (extra));
  json_object_set_object_member (record, kind, entry);
}

gboolean
mesh_account_data_can_play (JsonObject *record)
{
  JsonObject *entitlement = mesh_account_json_object (record, "entitlement");
  gboolean can_play = FALSE;
  if (entitlement && mesh_json_require_boolean (json_object_get_member (entitlement, "canPlayMinecraft"), "canPlayMinecraft", &can_play, NULL))
    return can_play;
  return *mesh_account_json_string (mesh_account_json_object (record, "profile"), "id") != '\0';
}
