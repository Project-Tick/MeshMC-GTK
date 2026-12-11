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

#include "mesh-onesix-version-format.h"
#include <string.h>

static const gchar *
string_field (JsonObject *record, const gchar *key)
{
  const gchar *text = mesh_json_require_string (json_object_get_member (record, key), key, NULL);
  return text ? text : "";
}

static JsonObject *
copy_object (JsonObject *input)
{
  JsonObject *output = json_object_new ();
  JsonObjectIter it;
  const gchar *name;
  JsonNode *value;
  json_object_iter_init (&it, input);
  while (json_object_iter_next (&it, &name, &value))
    json_object_set_member (output, name, json_node_copy (value));
  return output;
}

static gboolean
validate_strings (JsonObject *object, const gchar *const *keys, GError **error)
{
  for (; *keys; ++keys)
    {
      JsonNode *node = json_object_get_member (object, *keys);
      if (node && !mesh_json_require_string (node, *keys, error))
        return FALSE;
    }
  return TRUE;
}

static gboolean
validate_string_array (JsonNode *node, const gchar *key, GError **error)
{
  JsonArray *array = mesh_json_require_array (node, key, error);
  if (!array)
    return FALSE;
  for (guint i = 0; i < json_array_get_length (array); ++i)
    if (!mesh_json_require_string (json_array_get_element (array, i), key, error))
      return FALSE;
  return TRUE;
}

static JsonObject *
normalize_library (JsonObject *object)
{
  JsonObject *normalized = copy_object (object);
  JsonNode *legacy_url = json_object_get_member (object, "MMC-absulute_url");
  if (!json_object_has_member (normalized, "MMC-absoluteUrl") && legacy_url)
    json_object_set_member (normalized, "MMC-absoluteUrl", json_node_copy (legacy_url));
  return normalized;
}

static gboolean
collect_libraries (JsonArray *output, JsonObject *input, const gchar *key, GError **error)
{
  JsonNode *node = json_object_get_member (input, key);
  if (!node)
    return TRUE;
  JsonArray *array = mesh_json_require_array (node, key, error);
  if (!array)
    return FALSE;
  for (guint i = 0; i < json_array_get_length (array); ++i)
    {
      JsonObject *item = mesh_json_require_object (json_array_get_element (array, i), key, error);
      if (!item)
        return FALSE;
      JsonObject *result;
      if (g_str_equal (key, "+jarMods"))
        {
          const gchar *name = mesh_json_require_string (json_object_get_member (item, "name"), "Legacy jar mod name", error);
          if (!name)
            return FALSE;
          g_autofree gchar *uuid = g_uuid_string_random ();
          g_autofree gchar *coordinate = g_strconcat ("org.gnome.gitlab.msduman.meshmc.jarmods:", uuid, ":1", NULL);
          result = json_object_new ();
          json_object_set_string_member (result, "name", coordinate);
          json_object_set_string_member (result, "MMC-filename", name);
          json_object_set_string_member (result, "MMC-hint", "local");
          const gchar *original = string_field (item, "originalName");
          g_autofree gchar *display = g_strdup (*original ? original : string_field (input, "name"));
          if (!*original && g_str_has_suffix (display, " (jar mod)"))
            display[strlen (display) - strlen (" (jar mod)")] = '\0';
          json_object_set_string_member (result, "MMC-displayname", display);
        }
      else
        result = normalize_library (item);
      json_array_add_object_element (output, result);
    }
  return TRUE;
}

static gboolean
normalize_libraries (JsonObject *output, JsonObject *input, const gchar *key, const gchar *legacy, gboolean combine, GError **error)
{
  const gboolean present = json_object_has_member (input, key);
  const gboolean old = legacy && json_object_has_member (input, legacy);
  if (!present && !old)
    return TRUE;
  g_autoptr (JsonArray) result = json_array_new ();
  if (present && !collect_libraries (result, input, key, error))
    return FALSE;
  if (old && (!present || combine) && !collect_libraries (result, input, legacy, error))
    return FALSE;
  if (old)
    json_object_remove_member (output, legacy);
  json_object_set_array_member (output, key, g_steal_pointer (&result));
  return TRUE;
}

static gboolean
normalize_main_jar (JsonObject *output, JsonObject *input, GPtrArray *warnings, GError **error)
{
  JsonNode *node = json_object_get_member (input, "mainJar");
  if (node)
    {
      JsonObject *item = mesh_json_require_object (node, "mainJar", error);
      if (!item)
        return FALSE;
      json_object_set_object_member (output, "mainJar", normalize_library (item));
    }
  else if (*string_field (input, "id"))
    {
      g_autofree gchar *name = g_strdup_printf ("com.mojang:minecraft:%s:client", string_field (input, "id"));
      JsonObject *item = json_object_new ();
      json_object_set_string_member (item, "name", name);
      JsonNode *downloads_node = json_object_get_member (input, "downloads");
      JsonObject *downloads = (downloads_node && JSON_NODE_HOLDS_OBJECT (downloads_node)) ? json_node_get_object (downloads_node) : NULL;
      JsonNode *client = downloads ? json_object_get_member (downloads, "client") : NULL;
      if (client)
        {
          JsonObject *artifact = json_object_new ();
          json_object_set_member (artifact, "artifact", json_node_copy (client));
          json_object_set_object_member (item, "downloads", artifact);
        }
      else
        g_ptr_array_add (warnings, g_strdup ("URL for the main Minecraft JAR could not be determined"));
      json_object_set_object_member (output, "mainJar", item);
    }
  return TRUE;
}

MeshVersionFile *
mesh_onesix_version_read (JsonObject *input, gboolean require_order, GError **error)
{
  if (!mesh_meta_json_format_valid (input, FALSE, error))
    return NULL;
  const gchar *const strings[] = { "name", "uid", "fileId", "version", "id", "mainClass", "appletClass",
                                   "minecraftArguments", "processArguments", "assets", "type", "mcVersion", NULL };
  if (!validate_strings (input, strings, error))
    return NULL;
  const gchar *const list_keys[] = { "+tweakers", "+traits", NULL };
  for (const gchar *const *key = list_keys; *key; ++key)
    {
      JsonNode *node = json_object_get_member (input, *key);
      if (node && !validate_string_array (node, *key, error))
        return NULL;
    }
  g_autoptr (JsonObject) output = copy_object (input);
  g_autoptr (GPtrArray) warnings = g_ptr_array_new_with_free_func (g_free);
  if (!json_object_has_member (input, "uid") && json_object_has_member (input, "fileId"))
    json_object_set_string_member (output, "uid", string_field (input, "fileId"));
  if (!*string_field (input, "minecraftArguments"))
    {
      const gchar *process = string_field (input, "processArguments");
      const gchar *arguments = NULL;
      if (!g_ascii_strcasecmp (process, "legacy"))
        arguments = " ${auth_player_name} ${auth_session}";
      else if (!g_ascii_strcasecmp (process, "username_session"))
        arguments = "--username ${auth_player_name} --session ${auth_session}";
      else if (!g_ascii_strcasecmp (process, "username_session_version"))
        arguments = "--username ${auth_player_name} --session ${auth_session} --version ${profile_name}";
      else if (*process)
        g_ptr_array_add (warnings, g_strdup_printf ("Unknown processArguments value: %s", process));
      if (arguments)
        json_object_set_string_member (output, "minecraftArguments", arguments);
    }
  gint64 number;
  JsonNode *order = json_object_get_member (input, "order");
  if (order && !mesh_json_require_integer (order, "order", G_MININT, G_MAXINT, &number, error))
    return NULL;
  if (require_order && !order)
    g_ptr_array_add (warnings, g_strdup ("Version file is missing its order"));
  JsonNode *minimum = json_object_get_member (input, "minimumLauncherVersion");
  if (minimum)
    {
      if (!mesh_json_require_integer (minimum, "minimumLauncherVersion", G_MININT, G_MAXINT, &number, error))
        return NULL;
      if (number > 18)
        g_ptr_array_add (warnings, g_strdup ("Version requires a newer Minecraft launcher"));
    }
  gboolean volatile_flag;
  JsonNode *volatile_value = json_object_get_member (input, "volatile");
  if (volatile_value && !mesh_json_require_boolean (volatile_value, "volatile", &volatile_flag, error))
    return NULL;
  if (json_object_has_member (input, "libraries") && json_object_has_member (input, "+libraries"))
    g_ptr_array_add (warnings, g_strdup ("Version contains both libraries and +libraries"));
  const gchar *const removed[] = { "tweakers", "-libraries", "-tweakers", "-minecraftArguments", "+minecraftArguments", NULL };
  for (const gchar *const *key = removed; *key; ++key)
    if (json_object_has_member (input, *key))
      g_ptr_array_add (warnings, g_strdup_printf ("Unsupported version field: %s", *key));
  if (!normalize_libraries (output, input, "libraries", "+libraries", TRUE, error) ||
      !normalize_libraries (output, input, "mavenFiles", NULL, FALSE, error) ||
      !normalize_libraries (output, input, "jarMods", "+jarMods", FALSE, error) ||
      !normalize_libraries (output, input, "mods", NULL, FALSE, error) ||
      !normalize_main_jar (output, input, warnings, error))
    return NULL;

  const gchar *minecraft = string_field (input, "mcVersion");
  if (*minecraft)
    {
      g_autoptr (GPtrArray) previous = mesh_meta_json_requirements (input, "requires", error);
      if (!previous)
        return NULL;
      gboolean listed = FALSE;
      for (guint i = 0; i < previous->len; ++i)
        listed |= g_str_equal (((const MeshMetaRequirement *) previous->pdata[i])->uid, "net.minecraft");
      if (!listed)
        {
          MeshMetaRequirement legacy = { .uid = "net.minecraft", .equals = (gchar *) minecraft };
          g_autoptr (GPtrArray) combined = g_ptr_array_new ();
          for (guint i = 0; i < previous->len; ++i)
            g_ptr_array_add (combined, previous->pdata[i]);
          g_ptr_array_add (combined, &legacy);
          mesh_meta_json_write_requirements (output, "requires", combined);
        }
    }
  g_autoptr (GPtrArray) requires = mesh_meta_json_requirements (output, "requires", error);
  if (!requires)
    return NULL;
  g_autoptr (GPtrArray) conflicts = mesh_meta_json_requirements (output, "conflicts", error);
  if (!conflicts)
    return NULL;
  return mesh_version_file_new (output, requires, conflicts, warnings, error);
}

JsonNode *
mesh_onesix_version_write (MeshVersionFile *file)
{
  JsonObject *output = copy_object (mesh_version_file_document (file));
  json_object_set_int_member (output, "formatVersion", 1);
  JsonNode *node = json_node_new (JSON_NODE_OBJECT);
  json_node_take_object (node, output);
  return node;
}
