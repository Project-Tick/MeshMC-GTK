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

#include "mesh-mod-metadata-index.h"

#include "mesh-file-system.h"
#include "mesh-json-format.h"
#include "mesh-packwiz-sidecar.h"

typedef struct
{
  MeshModOrigin *origin;
  gchar *sidecar;
} OriginRecord;

struct _MeshModMetadataIndex
{
  GObject parent_instance;
  GMutex lock;
  gchar *root;
  gchar *directory;
  GHashTable *records;
};

G_DEFINE_FINAL_TYPE (MeshModMetadataIndex, mesh_mod_metadata_index, G_TYPE_OBJECT)

MeshModOrigin *
mesh_mod_origin_copy (const MeshModOrigin *origin)
{
  MeshModOrigin *copy = g_new (MeshModOrigin, 1);
  *copy = *origin;
  copy->filename = g_strdup (origin->filename);
  copy->platform = g_strdup (origin->platform);
  copy->project_id = g_strdup (origin->project_id);
  copy->version_id = g_strdup (origin->version_id);
  copy->name = g_strdup (origin->name);
  copy->slug = g_strdup (origin->slug);
  copy->side = g_strdup (origin->side);
  copy->download_url = g_strdup (origin->download_url);
  copy->version_number = g_strdup (origin->version_number);
  copy->sha1 = g_strdup (origin->sha1);
  copy->hash_format = g_strdup (origin->hash_format);
  copy->hash = g_strdup (origin->hash);
  copy->installed_at = origin->installed_at ? g_date_time_ref (origin->installed_at) : NULL;
  return copy;
}

void
mesh_mod_origin_free (MeshModOrigin *origin)
{
  g_free (origin->filename);
  g_free (origin->platform);
  g_free (origin->project_id);
  g_free (origin->version_id);
  g_free (origin->name);
  g_free (origin->slug);
  g_free (origin->side);
  g_free (origin->download_url);
  g_free (origin->version_number);
  g_free (origin->sha1);
  g_free (origin->hash_format);
  g_free (origin->hash);
  g_clear_pointer (&origin->installed_at, g_date_time_unref);
  g_free (origin);
}

static MeshModOrigin *
read_legacy (GBytes *bytes)
{
  g_autoptr (JsonNode) document = mesh_json_parse (bytes, TRUE, NULL);
  JsonObject *object = document ? mesh_json_require_object (document, "Provenance", NULL) : NULL;
  if (!object)
    return NULL;
  g_autoptr (MeshModOrigin) origin = g_new0 (MeshModOrigin, 1);
  origin->filename = g_strdup (mesh_json_require_string (json_object_get_member (object, "fileName"), "fileName", NULL));
  origin->platform = g_strdup (mesh_json_require_string (json_object_get_member (object, "platform"), "platform", NULL));
  origin->project_id = g_strdup (mesh_json_require_string (json_object_get_member (object, "projectId"), "projectId", NULL));
  origin->version_id = g_strdup (mesh_json_require_string (json_object_get_member (object, "versionId"), "versionId", NULL));
  origin->version_number = g_strdup (mesh_json_require_string (json_object_get_member (object, "versionNumber"), "versionNumber", NULL));
  origin->name = g_strdup (mesh_json_require_string (json_object_get_member (object, "name"), "name", NULL));
  origin->slug = g_strdup (mesh_json_require_string (json_object_get_member (object, "slug"), "slug", NULL));
  origin->download_url = g_strdup (mesh_json_require_string (json_object_get_member (object, "downloadUrl"), "downloadUrl", NULL));
  origin->sha1 = g_strdup (mesh_json_require_string (json_object_get_member (object, "sha1"), "sha1", NULL));
  if (!mesh_meta_valid_segment (origin->filename))
    return NULL;
  if (origin->sha1)
    {
      gchar *lower = g_ascii_strdown (origin->sha1, -1);
      g_free (origin->sha1);
      origin->sha1 = lower;
    }
  mesh_json_require_integer (json_object_get_member (object, "fileSize"), "fileSize", 0, G_MAXINT64, &origin->file_size, NULL);
  mesh_json_require_boolean (json_object_get_member (object, "isDependency"), "isDependency", &origin->dependency, NULL);
  origin->installed_at = mesh_json_require_time (json_object_get_member (object, "installedAt"), "installedAt", FALSE, NULL);
  return g_steal_pointer (&origin);
}

static void
record_free (gpointer data)
{
  OriginRecord *record = data;
  mesh_mod_origin_free (record->origin);
  g_free (record->sidecar);
  g_free (record);
}

static GHashTable *
records_new (void)
{
  return g_hash_table_new_full (g_str_hash, g_str_equal, g_free, record_free);
}

static void
finalize (GObject *object)
{
  MeshModMetadataIndex *index = MESH_MOD_METADATA_INDEX (object);
  g_mutex_clear (&index->lock);
  g_hash_table_unref (index->records);
  g_free (index->root);
  g_free (index->directory);
  G_OBJECT_CLASS (mesh_mod_metadata_index_parent_class)->finalize (object);
}

static void
mesh_mod_metadata_index_class_init (MeshModMetadataIndexClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = finalize;
}

static void
mesh_mod_metadata_index_init (MeshModMetadataIndex *index)
{
  g_mutex_init (&index->lock);
  index->records = records_new ();
}

MeshModMetadataIndex *
mesh_mod_metadata_index_new (const gchar *folder)
{
  MeshModMetadataIndex *index = g_object_new (MESH_TYPE_MOD_METADATA_INDEX, NULL);
  index->root = mesh_fs_absolute (folder);
  index->directory = g_build_filename (index->root, ".index", NULL);
  return index;
}

const gchar *
mesh_mod_metadata_index_directory (MeshModMetadataIndex *index)
{
  return index->directory;
}

gchar *
mesh_mod_canonical_filename (const gchar *filename)
{
  return g_str_has_suffix (filename, ".disabled") ? g_strndup (filename, strlen (filename) - strlen (".disabled")) : g_strdup (filename);
}

gchar *
mesh_mod_normalize_name (const gchar *name)
{
  g_autofree gchar *lower = g_ascii_strdown (name, -1);
  const gchar *loader = "(?:neo\\s*forge|forge|fabric|quilt|liteloader|babric|bta|legacy\\s*fabric|ornithe|rift)";
  g_autofree gchar *pattern = g_strdup_printf ("\\s*\\(%s(?:\\s*[/+,&]\\s*%s)*\\)\\s*", loader, loader);
  g_autoptr (GRegex) regex = g_regex_new (pattern, 0, 0, NULL);
  g_autofree gchar *plain = g_regex_replace_literal (regex, lower, -1, 0, "", 0, NULL);
  g_autoptr (GString) cleaned = g_string_new (NULL);
  for (const gchar *p = plain; *p; ++p)
    {
      if (g_ascii_isalnum (*p))
        g_string_append_c (cleaned, *p);
      else if (*p == ' ' && cleaned->len && cleaned->str[cleaned->len - 1] != ' ')
        g_string_append_c (cleaned, ' ');
    }
  if (cleaned->len && cleaned->str[cleaned->len - 1] == ' ')
    g_string_truncate (cleaned, cleaned->len - 1);
  return g_string_free (g_steal_pointer (&cleaned), FALSE);
}

static MeshModOrigin *
read_sidecar (const gchar *path, const gchar *filename)
{
  g_autoptr (GFile) file = g_file_new_for_path (path);
  g_autoptr (GBytes) bytes = mesh_fs_read_limited (file, 4 * 1024 * 1024, NULL, NULL);
  if (!bytes)
    return NULL;
  g_autofree gchar *slug = mesh_packwiz_slug (filename);
  return slug ? mesh_packwiz_parse (bytes, slug, NULL) : read_legacy (bytes);
}

gchar *
mesh_mod_metadata_index_discover_sidecar (MeshModMetadataIndex *index, const gchar *filename)
{
  g_autofree gchar *canonical = mesh_mod_canonical_filename (filename);
  g_autoptr (GDir) directory = g_dir_open (index->directory, 0, NULL);
  g_autofree gchar *legacy = NULL;
  const gchar *name;
  while (directory && (name = g_dir_read_name (directory)))
    {
      gboolean packwiz = mesh_packwiz_is_sidecar (name);
      if (!packwiz && !g_str_has_suffix (name, ".json"))
        continue;
      g_autofree gchar *path = g_build_filename (index->directory, name, NULL);
      g_autoptr (MeshModOrigin) origin = read_sidecar (path, name);
      if (!origin)
        continue;
      g_autofree gchar *described = mesh_mod_canonical_filename (origin->filename);
      if (!g_str_equal (canonical, described))
        continue;
      if (packwiz)
        return g_steal_pointer (&path);
      if (!legacy)
        legacy = g_steal_pointer (&path);
    }
  return g_steal_pointer (&legacy);
}

static gboolean
file_exists (MeshModMetadataIndex *index, const gchar *filename)
{
  g_autofree gchar *path = g_build_filename (index->root, filename, NULL);
  g_autofree gchar *disabled = g_strconcat (path, ".disabled", NULL);
  return g_file_test (path, G_FILE_TEST_EXISTS) || g_file_test (disabled, G_FILE_TEST_EXISTS);
}

gboolean
mesh_mod_metadata_index_load (MeshModMetadataIndex *index, GError **error)
{
  g_autoptr (GMutexLocker) lock = g_mutex_locker_new (&index->lock);
  g_autoptr (GHashTable) records = records_new ();
  g_autoptr (GError) read_error = NULL;
  g_autoptr (GDir) directory = g_dir_open (index->directory, 0, &read_error);
  if (!directory && !g_error_matches (read_error, G_FILE_ERROR, G_FILE_ERROR_NOENT))
    {
      g_propagate_error (error, g_steal_pointer (&read_error));
      return FALSE;
    }
  const gchar *name;
  while (directory && (name = g_dir_read_name (directory)))
    {
      gboolean packwiz = mesh_packwiz_is_sidecar (name);
      if (!packwiz && !g_str_has_suffix (name, ".json"))
        continue;
      g_autofree gchar *path = g_build_filename (index->directory, name, NULL);
      g_autoptr (MeshModOrigin) origin = read_sidecar (path, name);
      if (!origin)
        continue;
      g_autofree gchar *canonical = mesh_mod_canonical_filename (origin->filename);
      if (!packwiz && !file_exists (index, canonical))
        {
          g_autoptr (GFile) stale = g_file_new_for_path (path);
          g_file_delete (stale, NULL, NULL);
          continue;
        }
      if (!packwiz && g_hash_table_contains (records, canonical))
        continue;
      g_set_str (&origin->filename, canonical);
      OriginRecord *record = g_new (OriginRecord, 1);
      *record = (OriginRecord){ g_steal_pointer (&origin), g_strdup (name) };
      g_hash_table_replace (records, g_steal_pointer (&canonical), record);
    }
  g_hash_table_unref (index->records);
  index->records = g_steal_pointer (&records);
  return TRUE;
}

MeshModOrigin *
mesh_mod_metadata_index_get (MeshModMetadataIndex *index, const gchar *filename)
{
  g_autofree gchar *key = mesh_mod_canonical_filename (filename);
  g_autoptr (GMutexLocker) lock = g_mutex_locker_new (&index->lock);
  OriginRecord *entry = g_hash_table_lookup (index->records, key);
  return entry ? mesh_mod_origin_copy (entry->origin) : NULL;
}

GPtrArray *
mesh_mod_metadata_index_all (MeshModMetadataIndex *index)
{
  g_autoptr (GMutexLocker) lock = g_mutex_locker_new (&index->lock);
  GPtrArray *copy = g_ptr_array_new_with_free_func ((GDestroyNotify) mesh_mod_origin_free);
  GHashTableIter it;
  gpointer value;
  g_hash_table_iter_init (&it, index->records);
  while (g_hash_table_iter_next (&it, NULL, &value))
    g_ptr_array_add (copy, mesh_mod_origin_copy (((OriginRecord *) value)->origin));
  return copy;
}

MeshModOrigin *
mesh_mod_metadata_index_find_project (MeshModMetadataIndex *index, const gchar *platform, const gchar *project_id)
{
  g_autoptr (GPtrArray) items = mesh_mod_metadata_index_all (index);
  for (guint i = 0; i < items->len; ++i)
    {
      MeshModOrigin *entry = items->pdata[i];
      if (g_strcmp0 (entry->platform, platform) == 0 && g_strcmp0 (entry->project_id, project_id) == 0)
        return g_ptr_array_steal_index (items, i);
    }
  return NULL;
}

MeshModOrigin *
mesh_mod_metadata_index_find_name (MeshModMetadataIndex *index, const gchar *normalized_name)
{
  g_autoptr (GPtrArray) items = mesh_mod_metadata_index_all (index);
  for (guint i = 0; i < items->len; ++i)
    {
      MeshModOrigin *entry = items->pdata[i];
      g_autofree gchar *name = entry->name ? mesh_mod_normalize_name (entry->name) : NULL;
      if (name && *name && g_str_equal (name, normalized_name))
        return g_ptr_array_steal_index (items, i);
    }
  return NULL;
}

MeshModOrigin *
mesh_mod_metadata_index_find_sha1 (MeshModMetadataIndex *index, const gchar *sha1)
{
  g_autoptr (GPtrArray) items = mesh_mod_metadata_index_all (index);
  for (guint i = 0; i < items->len; ++i)
    {
      MeshModOrigin *entry = items->pdata[i];
      if (entry->sha1 && *entry->sha1 && g_ascii_strcasecmp (entry->sha1, sha1) == 0)
        return g_ptr_array_steal_index (items, i);
    }
  return NULL;
}

gchar *
mesh_mod_metadata_index_sidecar (MeshModMetadataIndex *index, const gchar *filename)
{
  g_autofree gchar *key = mesh_mod_canonical_filename (filename);
  g_autoptr (GMutexLocker) lock = g_mutex_locker_new (&index->lock);
  OriginRecord *entry = g_hash_table_lookup (index->records, key);
  return entry ? g_build_filename (index->directory, entry->sidecar, NULL) : NULL;
}

static gboolean
owned_by (const gchar *path, const gchar *name, const gchar *canonical)
{
  g_autoptr (MeshModOrigin) current = read_sidecar (path, name);
  g_autofree gchar *owner = current ? mesh_mod_canonical_filename (current->filename) : NULL;
  return g_strcmp0 (owner, canonical) == 0;
}

static gchar *
select_sidecar (MeshModMetadataIndex *index, const MeshModOrigin *origin)
{
  for (guint i = 0; i < 3; ++i)
    {
      g_autofree gchar *name = NULL;
      if (i < 2)
        name = mesh_packwiz_filename (origin, i == 1);
      else
        {
          g_autofree gchar *digest = g_compute_checksum_for_string (G_CHECKSUM_SHA256, origin->filename, -1);
          name = g_strdup_printf ("mod-%.16s.pw.toml", digest);
        }
      if (!name)
        continue;
      g_autofree gchar *path = g_build_filename (index->directory, name, NULL);
      if (!g_file_test (path, G_FILE_TEST_EXISTS | G_FILE_TEST_IS_SYMLINK) || owned_by (path, name, origin->filename))
        return g_steal_pointer (&name);
    }
  return NULL;
}

static gboolean
write_locked (MeshModMetadataIndex *index, const MeshModOrigin *input, GError **error)
{
  g_autoptr (MeshModOrigin) origin = mesh_mod_origin_copy (input);
  gchar *canonical = mesh_mod_canonical_filename (origin->filename);
  g_free (origin->filename);
  origin->filename = canonical;
  if (!mesh_meta_valid_segment (canonical))
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_FILENAME, "Invalid mod filename");
      return FALSE;
    }

  g_autofree gchar *name = select_sidecar (index, origin);
  if (!name)
    {
      g_set_error (error, G_IO_ERROR, G_IO_ERROR_EXISTS, "No free packwiz sidecar name for %s", canonical);
      return FALSE;
    }
  g_autofree gchar *path = g_build_filename (index->directory, name, NULL);
  g_autoptr (GBytes) data = mesh_packwiz_serialize (origin);
  if (!mesh_fs_write (path, data, error))
    return FALSE;

  OriginRecord *previous = g_hash_table_lookup (index->records, canonical);
  if (previous && !g_str_equal (previous->sidecar, name))
    {
      g_autofree gchar *old_path = g_build_filename (index->directory, previous->sidecar, NULL);
      if (owned_by (old_path, previous->sidecar, canonical))
        mesh_fs_remove (old_path, NULL);
    }
  OriginRecord *record = g_new (OriginRecord, 1);
  *record = (OriginRecord){ g_steal_pointer (&origin), g_steal_pointer (&name) };
  g_hash_table_replace (index->records, g_strdup (canonical), record);
  return TRUE;
}

gboolean
mesh_mod_metadata_index_put (MeshModMetadataIndex *index, const MeshModOrigin *origin, GError **error)
{
  g_autoptr (GMutexLocker) lock = g_mutex_locker_new (&index->lock);
  return write_locked (index, origin, error);
}

static gboolean
remove_locked (MeshModMetadataIndex *index, const gchar *key, GError **error)
{
  OriginRecord *record = g_hash_table_lookup (index->records, key);
  if (!record)
    return TRUE;
  g_autofree gchar *path = g_build_filename (index->directory, record->sidecar, NULL);
  if (owned_by (path, record->sidecar, key) && !mesh_fs_remove (path, error))
    return FALSE;
  g_hash_table_remove (index->records, key);
  return TRUE;
}

gboolean
mesh_mod_metadata_index_remove (MeshModMetadataIndex *index, const gchar *filename, GError **error)
{
  g_autofree gchar *key = mesh_mod_canonical_filename (filename);
  g_autoptr (GMutexLocker) lock = g_mutex_locker_new (&index->lock);
  return remove_locked (index, key, error);
}

gboolean
mesh_mod_metadata_index_rename (MeshModMetadataIndex *index, const gchar *old_name, const gchar *new_name, GError **error)
{
  g_autofree gchar *old_key = mesh_mod_canonical_filename (old_name);
  g_autofree gchar *new_key = mesh_mod_canonical_filename (new_name);
  if (g_str_equal (old_key, new_key))
    return TRUE;
  g_autoptr (GMutexLocker) lock = g_mutex_locker_new (&index->lock);
  OriginRecord *record = g_hash_table_lookup (index->records, old_key);
  if (!record)
    return TRUE;
  g_autoptr (MeshModOrigin) origin = mesh_mod_origin_copy (record->origin);
  g_set_str (&origin->filename, new_key);
  return write_locked (index, origin, error) && remove_locked (index, old_key, error);
}
