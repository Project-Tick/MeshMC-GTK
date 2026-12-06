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

#include "mesh-parsers.h"

static gboolean
missing (GError **error, const gchar *field)
{
  g_set_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "Authentication response is missing %s", field);
  return FALSE;
}

gboolean
mesh_auth_parse_access (JsonObject *account, const gchar *destination, JsonObject *response, GError **error)
{
  const gchar *token = mesh_account_json_string (response, "access_token");
  if (!*token)
    return missing (error, "an access token");
  gint64 issued = g_get_real_time () / G_USEC_PER_SEC;
  gint64 expires_in;
  if (!mesh_json_require_integer (json_object_get_member (response, "expires_in"), "expires_in", 0, G_MAXINT32, &expires_in, error))
    return FALSE;
  const gchar *refresh = mesh_account_json_string (response, "refresh_token");
  if (!*refresh)
    refresh = mesh_account_json_string (mesh_account_json_object (account, destination), "refresh_token");
  mesh_account_data_put_token (account, destination, token, refresh, issued, issued + expires_in, NULL);
  return TRUE;
}

gboolean
mesh_auth_parse_xbox (JsonObject *account, const gchar *destination, JsonObject *response, GError **error)
{
  const gchar *token = mesh_account_json_string (response, "Token");
  if (!*token)
    return missing (error, "the Xbox token");
  g_autoptr (GDateTime) issued = mesh_json_require_time (json_object_get_member (response, "IssueInstant"), "IssueInstant", FALSE, error);
  if (!issued)
    return FALSE;
  g_autoptr (GDateTime) expires = mesh_json_require_time (json_object_get_member (response, "NotAfter"), "NotAfter", FALSE, error);
  if (!expires)
    return FALSE;
  JsonObject *claims = mesh_account_json_object (response, "DisplayClaims");
  JsonArray *items = claims ? mesh_json_require_array (json_object_get_member (claims, "xui"), "Xbox claims", NULL) : NULL;
  for (guint i = 0; items && i < json_array_get_length (items); ++i)
    {
      JsonObject *entry = mesh_json_require_object (json_array_get_element (items, i), "Xbox identities", NULL);
      if (!*mesh_account_json_string (entry, "uhs"))
        continue;
      mesh_account_data_put_token (account, destination, token, NULL, g_date_time_to_unix (issued), g_date_time_to_unix (expires), entry);
      return TRUE;
    }
  return missing (error, "the Xbox user hash");
}

static JsonObject *
texture (JsonObject *source, const gchar *description_field)
{
  const gchar *id = mesh_account_json_string (source, "id");
  const gchar *url = mesh_account_json_string (source, "url");
  const gchar *description = mesh_account_json_string (source, description_field);
  if (!*id || !*url || !*description)
    return NULL;
  JsonObject *value = json_object_new ();
  json_object_set_string_member (value, "id", id);
  json_object_set_string_member (value, "url", url);
  json_object_set_string_member (value, description_field, description);
  return value;
}

gboolean
mesh_auth_parse_profile (JsonObject *account, JsonObject *response, GError **error)
{
  const gchar *id = mesh_account_json_string (response, "id");
  const gchar *name = mesh_account_json_string (response, "name");
  if (!*id || !*name)
    return missing (error, "the Minecraft profile ID or name");
  JsonObject *profile = json_object_new ();
  json_object_set_string_member (profile, "id", id);
  json_object_set_string_member (profile, "name", name);
  JsonArray *skins = mesh_json_require_array (json_object_get_member (response, "skins"), "skin list", NULL);
  JsonObject *skin = NULL;
  for (guint i = 0; skins && i < json_array_get_length (skins) && !skin; ++i)
    {
      JsonObject *source = mesh_json_require_object (json_array_get_element (skins, i), "skin", NULL);
      if (g_str_equal (mesh_account_json_string (source, "state"), "ACTIVE"))
        skin = texture (source, "variant");
    }
  if (!skin)
    {
      skin = json_object_new ();
      json_object_set_string_member (skin, "id", "");
      json_object_set_string_member (skin, "url", "");
      json_object_set_string_member (skin, "variant", "");
    }
  json_object_set_object_member (profile, "skin", skin);
  JsonArray *capes = mesh_json_require_array (json_object_get_member (response, "capes"), "cape list", NULL);
  JsonArray *stored = json_array_new ();
  for (guint i = 0; capes && i < json_array_get_length (capes); ++i)
    {
      JsonObject *source = mesh_json_require_object (json_array_get_element (capes, i), "cape", NULL);
      JsonObject *cape = texture (source, "alias");
      if (cape)
        {
          if (g_str_equal (mesh_account_json_string (source, "state"), "ACTIVE"))
            json_object_set_string_member (profile, "cape", mesh_account_json_string (cape, "id"));
          json_array_add_object_element (stored, cape);
        }
    }
  json_object_set_array_member (profile, "capes", stored);
  json_object_set_object_member (account, "profile", profile);
  return TRUE;
}

gboolean
mesh_auth_parse_entitlements (JsonObject *account, JsonObject *response, GError **error)
{
  JsonArray *items = mesh_json_require_array (json_object_get_member (response, "items"), "entitlements", error);
  if (!items)
    return FALSE;
  gboolean play = FALSE;
  gboolean owns = FALSE;
  for (guint i = 0; i < json_array_get_length (items); ++i)
    {
      JsonObject *item = mesh_json_require_object (json_array_get_element (items, i), "entitlement", NULL);
      const gchar *name = mesh_account_json_string (item, "name");
      play |= g_str_equal (name, "game_minecraft");
      owns |= g_str_equal (name, "product_minecraft");
    }
  JsonObject *record = json_object_new ();
  json_object_set_boolean_member (record, "canPlayMinecraft", play || owns);
  json_object_set_boolean_member (record, "ownsMinecraft", owns);
  json_object_set_object_member (account, "entitlement", record);
  return TRUE;
}

gboolean
mesh_auth_parse_rollout (JsonObject *response, const gchar *feature, gboolean *enabled, GError **error)
{
  if (g_strcmp0 (mesh_account_json_string (response, "feature"), feature) != 0)
    return missing (error, "the requested rollout feature");
  return mesh_json_require_boolean (json_object_get_member (response, "rollout"), "rollout", enabled, error);
}
