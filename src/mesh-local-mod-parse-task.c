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

#include "mesh-local-mod-parse-task.h"

#include <stdlib.h>
#include <toml.h>

#include "mesh-ini-file.h"
#include "mesh-json.h"
#include "mesh-zip.h"

G_DEFINE_AUTOPTR_CLEANUP_FUNC (toml_table_t, toml_free)

static gchar *
string_field (JsonObject *object, const gchar *name)
{
  return object ? g_strdup (mesh_json_require_string (json_object_get_member (object, name), name, NULL)) : NULL;
}

static JsonObject *
object_field (JsonObject *object, const gchar *name)
{
  return object ? mesh_json_require_object (json_object_get_member (object, name), name, NULL) : NULL;
}

static JsonArray *
array_field (JsonObject *object, const gchar *name)
{
  return object ? mesh_json_require_array (json_object_get_member (object, name), name, NULL) : NULL;
}

static GStrv
authors (JsonArray *array)
{
  g_autoptr (GPtrArray) result = g_ptr_array_new_with_free_func (g_free);
  for (guint i = 0; array && i < json_array_get_length (array); ++i)
    {
      JsonNode *node = json_array_get_element (array, i);
      const gchar *name = mesh_json_require_string (node, "author", NULL);
      if (name && *name)
        g_ptr_array_add (result, g_strdup (name));
      else if (JSON_NODE_HOLDS_OBJECT (node))
        {
          gchar *structured = string_field (json_node_get_object (node), "name");
          if (structured)
            g_ptr_array_add (result, structured);
        }
    }
  g_ptr_array_add (result, NULL);
  return (GStrv) g_ptr_array_free (g_steal_pointer (&result), FALSE);
}

static gchar *
fix_homepage (gchar *value)
{
  if (!value)
    return NULL;
  g_strstrip (value);
  if (!*value || g_str_has_prefix (value, "http://") || g_str_has_prefix (value, "https://") || g_str_has_prefix (value, "ftp://"))
    return value;
  gchar *result = g_strconcat ("http://", value, NULL);
  g_free (value);
  return result;
}

static MeshModDetails *
legacy_forge (JsonNode *document)
{
  JsonArray *list = mesh_json_require_array (document, "Mods", NULL);
  if (!list && JSON_NODE_HOLDS_OBJECT (document))
    {
      JsonObject *record = json_node_get_object (document);
      JsonNode *version = json_object_get_member (record, "modinfoversion");
      if (!version)
        version = json_object_get_member (record, "modListVersion");
      gint64 number;
      if (!mesh_json_require_integer (version, "mod info version", 2, 2, &number, NULL))
        return NULL;
      list = array_field (record, "modlist");
      if (!list)
        list = array_field (record, "modList");
    }
  JsonObject *mod = list && json_array_get_length (list) > 0 ? mesh_json_require_object (json_array_get_element (list, 0), "Forge mod", NULL) : NULL;
  if (!mod)
    return NULL;
  MeshModDetails *details = g_new0 (MeshModDetails, 1);
  details->id = string_field (mod, "modid");
  details->name = string_field (mod, "name");
  if (g_strcmp0 (details->name, "Example Mod") == 0)
    g_clear_pointer (&details->name, g_free);
  details->version = string_field (mod, "version");
  details->description = string_field (mod, "description");
  details->credits = string_field (mod, "credits");
  details->homepage = fix_homepage (string_field (mod, "url"));
  details->update_url = string_field (mod, "updateUrl");
  JsonArray *names = array_field (mod, "authorList");
  details->authors = authors (names && json_array_get_length (names) ? names : array_field (mod, "authors"));
  return details;
}

static MeshModDetails *
forge_properties (GBytes *bytes)
{
  MeshModDetails *details = g_new0 (MeshModDetails, 1);
  details->id = g_strdup ("Forge");
  details->name = g_strdup ("Minecraft Forge");
  details->homepage = g_strdup ("http://www.minecraftforge.net/forum/");
  g_autoptr (GHashTable) settings = mesh_ini_parse (bytes, NULL);
  const gchar *const keys[] = { "major", "minor", "revision", "build" };
  const gchar *parts[5] = { 0 };
  for (guint i = 0; settings && i < G_N_ELEMENTS (keys); ++i)
    {
      g_autofree gchar *key = g_strdup_printf ("forge.%s.number", keys[i]);
      const gchar *value = g_hash_table_lookup (settings, key);
      parts[i] = value ? value : "0";
    }
  if (settings)
    details->version = g_strjoinv (".", (GStrv) parts);
  return details;
}

static gchar *
toml_string (toml_table_t *table, const gchar *key)
{
  toml_datum_t datum = toml_string_in (table, key);
  if (!datum.ok)
    return NULL;
  gchar *result = g_strdup (datum.u.s);
  free (datum.u.s);
  return result;
}

static gchar *
toml_prefer (toml_table_t *root, toml_table_t *mod, const gchar *key)
{
  gchar *value = toml_string (root, key);
  return value ? value : toml_string (mod, key);
}

static MeshModDetails *
forge_toml (GBytes *bytes)
{
  gsize length;
  const gchar *raw = g_bytes_get_data (bytes, &length);
  g_autofree gchar *text = g_strndup (raw, length);
  char error[256];
  g_autoptr (toml_table_t) root = toml_parse (text, error, sizeof error);
  toml_array_t *mods = root ? toml_array_in (root, "mods") : NULL;
  toml_table_t *mod = mods ? toml_table_at (mods, 0) : NULL;
  if (!mod)
    return NULL;
  MeshModDetails *details = g_new0 (MeshModDetails, 1);
  details->id = toml_string (mod, "modId");
  details->name = toml_string (mod, "displayName");
  details->version = toml_string (mod, "version");
  details->description = toml_string (mod, "description");
  details->credits = toml_prefer (root, mod, "credits");
  details->homepage = fix_homepage (toml_prefer (root, mod, "displayURL"));
  gchar *author = toml_prefer (root, mod, "authors");
  if (author)
    {
      details->authors = g_new0 (gchar *, 2);
      details->authors[0] = author;
    }
  return details;
}

static MeshModDetails *
other_json (JsonObject *root, guint kind)
{
  g_autoptr (MeshModDetails) details = g_new0 (MeshModDetails, 1);
  if (kind == 0)
    {
      details->id = string_field (root, "name");
      details->name = g_strdup (details->id);
      details->version = string_field (root, "version");
      if (!details->version)
        details->version = string_field (root, "revision");
      details->minecraft_version = string_field (root, "mcversion");
      details->description = string_field (root, "description");
      details->homepage = string_field (root, "url");
      gchar *author = string_field (root, "author");
      if (author)
        {
          details->authors = g_new0 (gchar *, 2);
          details->authors[0] = author;
        }
    }
  else if (kind == 1)
    {
      details->id = string_field (root, "id");
      details->name = string_field (root, "name");
      details->version = string_field (root, "version");
      details->description = string_field (root, "description");
      details->homepage = string_field (object_field (root, "contact"), "homepage");
      details->authors = authors (array_field (root, "authors"));
    }
  else
    {
      JsonObject *loader = object_field (root, "quilt_loader");
      if (!loader)
        return NULL;
      JsonObject *meta = object_field (loader, "metadata");
      details->id = string_field (loader, "id");
      details->name = string_field (meta, "name");
      details->version = string_field (loader, "version");
      details->description = string_field (meta, "description");
      details->homepage = string_field (object_field (meta, "contact"), "homepage");
      if (!details->homepage)
        details->homepage = string_field (object_field (root, "contact"), "homepage");
      JsonObject *names = object_field (meta, "contributors");
      if (names)
        {
          g_autoptr (GList) members = json_object_get_members (names);
          details->authors = g_new0 (gchar *, g_list_length (members) + 1);
          guint i = 0;
          for (GList *item = members; item; item = item->next)
            details->authors[i++] = g_strdup (item->data);
        }
    }
  if (!details->name)
    details->name = g_strdup (details->id);
  return g_steal_pointer (&details);
}

static gchar *
implementation_version (const gchar *path)
{
  g_autoptr (GBytes) manifest = mesh_zip_read_file (path, "META-INF/MANIFEST.MF", 1024 * 1024, NULL, NULL);
  if (!manifest)
    return g_strdup ("NONE");
  gsize size;
  const gchar *raw = g_bytes_get_data (manifest, &size);
  g_autofree gchar *text = g_strndup (raw, size);
  g_auto (GStrv) lines = g_strsplit (text, "\n", -1);
  for (guint i = 0; lines[i]; ++i)
    {
      const gchar *prefix = "Implementation-Version: ";
      if (!g_str_has_prefix (lines[i], prefix))
        continue;
      gchar *version = g_strstrip (lines[i] + strlen (prefix));
      if (*version && !strstr (version, "task ':jar' property 'archiveVersion'"))
        return g_strdup (version);
    }
  return g_strdup ("NONE");
}

MeshModDetails *
mesh_mod_parse_local (const gchar *path, MeshModKind kind)
{
  enum
  {
    TOML,
    MCINFO,
    FABRIC,
    QUILT,
    PROPERTIES,
    LITEMOD
  };
  static const gchar *const notices[] = { "META-INF/mods.toml", "mcmod.info", "fabric.mod.json",
                                          "quilt.mod.json", "forgeversion.properties", "litemod.json" };
  if (kind == MESH_MOD_FILE)
    return NULL;
  const guint start = kind == MESH_MOD_DIRECTORY ? MCINFO : kind == MESH_MOD_LITEMOD ? LITEMOD
                                                                                     : TOML;
  const guint end = kind == MESH_MOD_DIRECTORY ? MCINFO : kind == MESH_MOD_LITEMOD ? LITEMOD
                                                                                   : PROPERTIES;
  for (guint i = start; i <= end; ++i)
    {
      g_autoptr (GBytes) bytes = NULL;
      if (kind == MESH_MOD_DIRECTORY)
        {
          g_autofree gchar *child = g_build_filename (path, notices[i], NULL);
          g_autoptr (GFile) file = g_file_new_for_path (child);
          bytes = mesh_fs_read_limited (file, 4 * 1024 * 1024, NULL, NULL);
        }
      else
        bytes = mesh_zip_read_file (path, notices[i], 4 * 1024 * 1024, NULL, NULL);
      if (!bytes)
        continue;
      if (i == TOML)
        {
          MeshModDetails *details = forge_toml (bytes);
          if (details && g_strcmp0 (details->version, "${file.jarVersion}") == 0)
            {
              g_free (details->version);
              details->version = implementation_version (path);
            }
          return details;
        }
      if (i == PROPERTIES)
        return forge_properties (bytes);
      g_autoptr (JsonNode) json = mesh_json_parse (bytes, TRUE, NULL);
      if (!json)
        return NULL;
      if (i == MCINFO)
        return legacy_forge (json);
      JsonObject *root = mesh_json_require_object (json, "Mod metadata", NULL);
      return root ? other_json (root, i == LITEMOD ? 0 : i == FABRIC ? 1
                                                                     : 2)
                  : NULL;
    }
  return NULL;
}

typedef struct
{
  gchar *path;
  MeshModKind kind;
} ParseData;

static void
parse_data_free (gpointer data)
{
  ParseData *job = data;
  g_free (job->path);
  g_free (job);
}

static void
worker (GTask *task, gpointer source, gpointer data, GCancellable *cancellable)
{
  (void) source;
  (void) cancellable;
  ParseData *job = data;
  g_task_return_pointer (task, mesh_mod_parse_local (job->path, job->kind), (GDestroyNotify) mesh_mod_details_free);
}

void
mesh_mod_parse_local_async (MeshMod *mod, GCancellable *cancellable, GAsyncReadyCallback callback, gpointer data)
{
  g_autoptr (GTask) task = g_task_new (mod, cancellable, callback, data);
  g_task_set_source_tag (task, mesh_mod_parse_local_async);
  ParseData *job = g_new (ParseData, 1);
  *job = (ParseData){ g_strdup (mesh_mod_path (mod)), mesh_mod_kind (mod) };
  g_task_set_task_data (task, job, parse_data_free);
  g_task_run_in_thread (task, worker);
}

MeshModDetails *
mesh_mod_parse_local_finish (MeshMod *mod, GAsyncResult *result, GError **error)
{
  g_return_val_if_fail (g_task_is_valid (result, mod), NULL);
  return g_task_propagate_pointer (G_TASK (result), error);
}
