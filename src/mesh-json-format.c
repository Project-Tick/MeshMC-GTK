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

#include "mesh-json-format.h"
#include <string.h>

gboolean
mesh_meta_valid_segment (const gchar *name)
{
  if (!name || !*name || *name == '.' || !g_utf8_validate (name, -1, NULL) ||
      strpbrk (name, "/\\:<>\"|?*"))
    return FALSE;
  const gsize length = strlen (name);
  if (length > 180 || name[length - 1] == '.' || name[length - 1] == ' ')
    return FALSE;
  for (const gchar *p = name; *p; ++p)
    if ((guchar) *p < 0x20 || *p == 0x7f)
      return FALSE;
#ifdef G_OS_WIN32
  g_autofree gchar *base = g_ascii_strup (name, strcspn (name, "."));
  if (g_str_equal (base, "CON") || g_str_equal (base, "PRN") || g_str_equal (base, "AUX") ||
      g_str_equal (base, "NUL") || (strlen (base) == 4 && g_ascii_isdigit (base[3]) && (g_str_has_prefix (base, "COM") || g_str_has_prefix (base, "LPT"))))
    return FALSE;
#endif
  return TRUE;
}

gboolean
mesh_meta_json_format_valid (JsonObject *object, gboolean required, GError **error)
{
  JsonNode *format = json_object_get_member (object, "formatVersion");
  if (!format && !required)
    return TRUE;
  gint64 version;
  return mesh_json_require_integer (format, "Metadata formatVersion", 0, 1, &version, error);
}

static const gchar *
optional_string (JsonObject *record, const gchar *name)
{
  const gchar *text = mesh_json_require_string (json_object_get_member (record, name), name, NULL);
  return text ? text : "";
}

static gboolean
optional_boolean (JsonObject *record, const gchar *name)
{
  gboolean value = FALSE;
  mesh_json_require_boolean (json_object_get_member (record, name), name, &value, NULL);
  return value;
}

static const gchar *
segment (JsonObject *object, const gchar *key, GError **error)
{
  const gchar *value = mesh_json_require_string (json_object_get_member (object, key), key, error);
  if (value && !mesh_meta_valid_segment (value))
    {
      g_set_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "Invalid metadata %s: %s", key, value);
      return NULL;
    }
  return value;
}

static gchar *
read_digest (JsonObject *object, GError **error)
{
  JsonNode *node = json_object_get_member (object, "sha256");
  g_autoptr (GBytes) hex = mesh_json_require_hex (node, "sha256", 32, error);
  return hex ? g_ascii_strdown (json_node_get_string (node), -1) : NULL;
}

static void
requirement_free (gpointer data)
{
  MeshMetaRequirement *entry = data;
  g_free (entry->uid);
  g_free (entry->equals);
  g_free (entry->suggests);
  g_free (entry);
}

static gint
compare_requirements (gconstpointer a, gconstpointer b)
{
  return g_strcmp0 ((*(MeshMetaRequirement *const *) a)->uid, (*(MeshMetaRequirement *const *) b)->uid);
}

GPtrArray *
mesh_meta_json_requirements (JsonObject *object, const gchar *key, GError **error)
{
  g_autoptr (GPtrArray) requirements = g_ptr_array_new_with_free_func (requirement_free);
  JsonNode *member = json_object_get_member (object, key);
  if (!member)
    return g_steal_pointer (&requirements);
  JsonArray *array = mesh_json_require_array (member, key, error);
  if (!array)
    return NULL;
  g_autoptr (GHashTable) seen = g_hash_table_new (g_str_hash, g_str_equal);
  for (guint i = 0; i < json_array_get_length (array); ++i)
    {
      JsonObject *record = mesh_json_require_object (json_array_get_element (array, i), key, error);
      const gchar *uid = record ? segment (record, "uid", error) : NULL;
      if (!uid)
        return NULL;
      if (!g_hash_table_add (seen, (gpointer) uid))
        continue;
      MeshMetaRequirement *entry = g_new (MeshMetaRequirement, 1);
      *entry = (MeshMetaRequirement){ g_strdup (uid), g_strdup (optional_string (record, "equals")),
                                      g_strdup (optional_string (record, "suggests")) };
      g_ptr_array_add (requirements, entry);
    }
  g_ptr_array_sort (requirements, compare_requirements);
  return g_steal_pointer (&requirements);
}

void
mesh_meta_json_write_requirements (JsonObject *object, const gchar *key, GPtrArray *requirements)
{
  if (!requirements || !requirements->len)
    return;
  JsonArray *array = json_array_new ();
  for (guint i = 0; i < requirements->len; ++i)
    {
      const MeshMetaRequirement *entry = requirements->pdata[i];
      JsonObject *record = json_object_new ();
      json_object_set_string_member (record, "uid", entry->uid);
      if (entry->equals && *entry->equals)
        json_object_set_string_member (record, "equals", entry->equals);
      if (entry->suggests && *entry->suggests)
        json_object_set_string_member (record, "suggests", entry->suggests);
      json_array_add_object_element (array, record);
    }
  json_object_set_array_member (object, key, array);
}

static void
package_free (gpointer data)
{
  MeshMetaPackageInfo *info = data;
  g_free (info->uid);
  g_free (info->name);
  g_free (info->sha256);
  g_free (info);
}

GPtrArray *
mesh_meta_json_packages (JsonObject *root, GError **error)
{
  if (!mesh_meta_json_format_valid (root, TRUE, error))
    return NULL;
  JsonArray *entries = mesh_json_require_array (json_object_get_member (root, "packages"), "packages", error);
  if (!entries)
    return NULL;
  g_autoptr (GPtrArray) result = g_ptr_array_new_with_free_func (package_free);
  g_autoptr (GHashTable) seen = g_hash_table_new (g_str_hash, g_str_equal);
  for (guint i = 0; i < json_array_get_length (entries); ++i)
    {
      JsonObject *item = mesh_json_require_object (json_array_get_element (entries, i), "package", error);
      const gchar *uid = item ? segment (item, "uid", error) : NULL;
      if (!uid)
        return NULL;
      if (!g_hash_table_add (seen, (gpointer) uid))
        {
          g_set_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "Duplicate metadata package: %s", uid);
          return NULL;
        }
      g_autofree gchar *hash = read_digest (item, error);
      if (!hash)
        return NULL;
      MeshMetaPackageInfo *info = g_new (MeshMetaPackageInfo, 1);
      *info = (MeshMetaPackageInfo){ g_strdup (uid), g_strdup (optional_string (item, "name")), g_steal_pointer (&hash) };
      g_ptr_array_add (result, info);
    }
  return g_steal_pointer (&result);
}

void
mesh_meta_version_info_free (MeshMetaVersionInfo *info)
{
  g_free (info->version);
  g_free (info->type);
  g_free (info->sha256);
  g_clear_pointer (&info->requires, g_ptr_array_unref);
  g_clear_pointer (&info->conflicts, g_ptr_array_unref);
  g_free (info);
}

MeshMetaVersionInfo *
mesh_meta_json_version (JsonObject *object, gboolean listed, GError **error)
{
  const gchar *version = segment (object, "version", error);
  if (!version)
    return NULL;
  if (!g_ascii_strcasecmp (version, "index"))
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "Reserved metadata version name");
      return NULL;
    }
  g_autoptr (GDateTime) release = mesh_json_require_time (json_object_get_member (object, "releaseTime"),
                                                          "releaseTime", FALSE, error);
  if (!release)
    return NULL;
  g_autoptr (MeshMetaVersionInfo) info = g_new0 (MeshMetaVersionInfo, 1);
  if (listed)
    {
      info->sha256 = read_digest (object, error);
      if (!info->sha256)
        return NULL;
    }
  info->requires = mesh_meta_json_requirements (object, "requires", error);
  if (!info->requires)
    return NULL;
  info->conflicts = mesh_meta_json_requirements (object, "conflicts", error);
  if (!info->conflicts)
    return NULL;
  info->version = g_strdup (version);
  info->type = g_strdup (optional_string (object, "type"));
  info->released = g_date_time_to_unix (release);
  info->recommended = optional_boolean (object, "recommended");
  info->volatile_version = optional_boolean (object, "volatile");
  return g_steal_pointer (&info);
}

GPtrArray *
mesh_meta_json_versions (JsonObject *root, GError **error)
{
  if (!mesh_meta_json_format_valid (root, TRUE, error))
    return NULL;
  JsonArray *array = mesh_json_require_array (json_object_get_member (root, "versions"), "versions", error);
  if (!array)
    return NULL;
  g_autoptr (GPtrArray) result = g_ptr_array_new_with_free_func ((GDestroyNotify) mesh_meta_version_info_free);
  g_autoptr (GHashTable) seen = g_hash_table_new (g_str_hash, g_str_equal);
  for (guint i = 0; i < json_array_get_length (array); ++i)
    {
      JsonObject *item = mesh_json_require_object (json_array_get_element (array, i), "version", error);
      g_autoptr (MeshMetaVersionInfo) info = item ? mesh_meta_json_version (item, TRUE, error) : NULL;
      if (!info)
        return NULL;
      if (!g_hash_table_add (seen, info->version))
        {
          g_set_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "Duplicate metadata version: %s", info->version);
          return NULL;
        }
      g_ptr_array_add (result, g_steal_pointer (&info));
    }
  return g_steal_pointer (&result);
}
