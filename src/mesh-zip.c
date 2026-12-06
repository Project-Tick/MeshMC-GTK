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

#include "mesh-zip.h"

#include <errno.h>
#include <string.h>

#include <archive.h>
#include <archive_entry.h>
#include <glib/gstdio.h>

typedef struct
{
  struct archive *archive;
  gchar *temporary_path;
  const gchar *output_path;
  gint fd;
} ZipWriter;

static gboolean
archive_error (struct archive *archive, GError **error)
{
  const gchar *reason = archive_error_string (archive);
  g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, reason ? reason : "ZIP operation failed");
  return FALSE;
}

static gboolean
file_error (const gchar *path, GError **error)
{
  const gint code = errno;
  g_set_error (error, G_IO_ERROR, g_io_error_from_errno (code), "%s: %s", path, g_strerror (code));
  return FALSE;
}

static void
writer_clear (ZipWriter *writer)
{
  if (writer->archive)
    archive_write_free (writer->archive);
  if (writer->fd >= 0)
    g_close (writer->fd, NULL);
  if (writer->temporary_path)
    {
      g_unlink (writer->temporary_path);
      g_free (writer->temporary_path);
    }
}

G_DEFINE_AUTO_CLEANUP_CLEAR_FUNC (ZipWriter, writer_clear)
typedef struct archive ZipReader;
G_DEFINE_AUTOPTR_CLEANUP_FUNC (ZipReader, archive_read_free)
typedef struct archive_entry ZipEntry;
G_DEFINE_AUTOPTR_CLEANUP_FUNC (ZipEntry, archive_entry_free)

static gboolean
writer_open (ZipWriter *writer, const gchar *path, GError **error)
{
  if (!mesh_fs_ensure_parent (path, error))
    return FALSE;
  writer->output_path = path;
  writer->temporary_path = g_strconcat (path, ".XXXXXX", NULL);
  writer->fd = g_mkstemp (writer->temporary_path);
  if (writer->fd < 0)
    {
      g_clear_pointer (&writer->temporary_path, g_free);
      return file_error (path, error);
    }

  writer->archive = archive_write_new ();
  return (archive_write_set_format_zip (writer->archive) == ARCHIVE_OK &&
          archive_write_open_fd (writer->archive, writer->fd) == ARCHIVE_OK) ||
         archive_error (writer->archive, error);
}

static gboolean
writer_commit (ZipWriter *writer, GCancellable *cancellable, GError **error)
{
  if (archive_write_close (writer->archive) != ARCHIVE_OK)
    return archive_error (writer->archive, error);

  const gint fd = writer->fd;
  writer->fd = -1;
  if (!g_close (fd, error) || g_cancellable_set_error_if_cancelled (cancellable, error))
    return FALSE;
  if (g_rename (writer->temporary_path, writer->output_path) != 0)
    return file_error (writer->output_path, error);
  g_clear_pointer (&writer->temporary_path, g_free);
  return TRUE;
}

static gboolean
write_data (struct archive *archive, const void *data, gsize size, GError **error)
{
  const gchar *cursor = data;
  while (size)
    {
      const la_ssize_t transferred = archive_write_data (archive, cursor, size);
      if (transferred <= 0)
        return archive_error (archive, error);
      cursor += transferred;
      size -= transferred;
    }
  return TRUE;
}

static gboolean
valid_entry_name (const gchar *name)
{
  if (!name || !*name || name[0] == '/' || strchr (name, '\\') ||
      (g_ascii_isalpha (name[0]) && name[1] == ':'))
    return FALSE;

  g_auto (GStrv) components = g_strsplit (name, "/", -1);
  for (gchar **p = components; *p; ++p)
    if (g_str_equal (*p, ".."))
      return FALSE;
  return TRUE;
}

static gboolean
write_entry (ZipWriter *writer, const MeshZipEntry *item, GCancellable *cancellable, GError **error)
{
  if (!valid_entry_name (item->name))
    {
      g_set_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_FILENAME, "Invalid ZIP entry name: %s", item->name);
      return FALSE;
    }

  g_autoptr (ZipEntry) entry = archive_entry_new ();
  g_autoptr (GFileInputStream) stream = NULL;
  archive_entry_set_pathname_utf8 (entry, item->name);
  archive_entry_set_filetype (entry, item->directory ? AE_IFDIR : AE_IFREG);
  archive_entry_set_perm (entry, item->directory ? 0755 : 0644);
  if (item->source)
    {
      g_autoptr (GFile) file = g_file_new_for_path (item->source);
      const gchar *attrs = "standard::size,standard::type,time::modified,unix::mode";
      g_autoptr (GFileInfo) info = NULL;
      if (item->directory)
        info = g_file_query_info (file, attrs, G_FILE_QUERY_INFO_NONE, cancellable, error);
      else
        {
          stream = g_file_read (file, cancellable, error);
          if (stream)
            info = g_file_input_stream_query_info (stream, attrs, cancellable, error);
        }
      if (!info)
        return FALSE;
      if (!item->directory && g_file_info_get_file_type (info) != G_FILE_TYPE_REGULAR)
        {
          g_set_error (error, G_IO_ERROR, G_IO_ERROR_NOT_REGULAR_FILE, "%s is not a regular file", item->source);
          return FALSE;
        }
      archive_entry_set_size (entry, item->directory ? 0 : g_file_info_get_size (info));
      archive_entry_set_mtime (entry, g_file_info_get_attribute_uint64 (info, G_FILE_ATTRIBUTE_TIME_MODIFIED), 0);
      if (g_file_info_has_attribute (info, G_FILE_ATTRIBUTE_UNIX_MODE))
        archive_entry_set_perm (entry, g_file_info_get_attribute_uint32 (info, G_FILE_ATTRIBUTE_UNIX_MODE) & 0777);
    }
  else
    archive_entry_set_size (entry, item->contents ? g_bytes_get_size (item->contents) : 0);

  if (archive_write_header (writer->archive, entry) != ARCHIVE_OK)
    return archive_error (writer->archive, error);
  if (item->contents)
    {
      gsize size;
      const void *data = g_bytes_get_data (item->contents, &size);
      if (!write_data (writer->archive, data, size, error))
        return FALSE;
    }
  if (stream)
    {
      gchar buffer[64 * 1024];
      gssize count;
      gint64 remaining = archive_entry_size (entry);
      while (remaining > 0)
        {
          count = g_input_stream_read (G_INPUT_STREAM (stream), buffer, MIN ((gint64) sizeof (buffer), remaining),
                                       cancellable, error);
          if (count < 0)
            return FALSE;
          if (!count)
            {
              g_set_error (error, G_IO_ERROR, G_IO_ERROR_PARTIAL_INPUT, "%s changed while being archived", item->source);
              return FALSE;
            }
          if (!write_data (writer->archive, buffer, count, error))
            return FALSE;
          remaining -= count;
        }
    }
  return archive_write_finish_entry (writer->archive) == ARCHIVE_OK || archive_error (writer->archive, error);
}

gboolean
mesh_zip_write (const gchar *output, const MeshZipEntry *entries, guint length, GCancellable *cancellable, MeshZipProgress progress, gpointer user_data, GError **error)
{
  g_auto (ZipWriter) writer = { .fd = -1 };
  if (g_cancellable_set_error_if_cancelled (cancellable, error) || !writer_open (&writer, output, error))
    return FALSE;

  for (guint i = 0; i < length; ++i)
    {
      if (progress)
        progress (entries[i].name, i, length, user_data);
      if (g_cancellable_set_error_if_cancelled (cancellable, error) ||
          (!entries[i].skip && !write_entry (&writer, &entries[i], cancellable, error)))
        return FALSE;
    }
  if (!writer_commit (&writer, cancellable, error))
    return FALSE;
  if (progress)
    progress (NULL, length, length, user_data);
  return TRUE;
}

typedef struct
{
  GPtrArray *files;
  ZipWriter *writer;
  const gchar *prefix;
  const gchar *skip_output;
  GHashTable *added;
  MeshPathFilter exclude;
  gpointer user_data;
} ZipTraversal;

static gint
compare_children (gconstpointer a, gconstpointer b)
{
  GFileInfo *left = *(GFileInfo *const *) a;
  GFileInfo *right = *(GFileInfo *const *) b;
  const gboolean left_dir = g_file_info_get_file_type (left) == G_FILE_TYPE_DIRECTORY;
  const gboolean right_dir = g_file_info_get_file_type (right) == G_FILE_TYPE_DIRECTORY;
  if (left_dir != right_dir)
    return left_dir ? -1 : 1;
  return g_utf8_collate (g_file_info_get_name (left), g_file_info_get_name (right));
}

static gboolean
traverse_directory (ZipTraversal *traversal, GFile *folder, const gchar *relative, GError **error)
{
  const gchar *attrs = "standard::name,standard::type,standard::is-symlink";
  g_autoptr (GFileEnumerator) iterator = g_file_enumerate_children (folder, attrs, G_FILE_QUERY_INFO_NONE, NULL, error);
  if (!iterator)
    return FALSE;
  g_autoptr (GPtrArray) children = g_ptr_array_new_with_free_func (g_object_unref);
  GFileInfo *info;
  for (;;)
    {
      if (!g_file_enumerator_iterate (iterator, &info, NULL, NULL, error))
        return FALSE;
      if (!info)
        break;
      g_ptr_array_add (children, g_object_ref (info));
    }
  g_ptr_array_sort (children, compare_children);
  for (guint i = 0; i < children->len; ++i)
    {
      info = g_ptr_array_index (children, i);
      const gchar *name = g_file_info_get_name (info);
      g_autofree gchar *path = *relative ? g_strconcat (relative, "/", name, NULL) : g_strdup (name);
      const gboolean excluded = traversal->exclude && traversal->exclude (path, traversal->user_data);
      g_autoptr (GFile) child = g_file_get_child (folder, name);
      g_autofree gchar *absolute = g_file_get_path (child);
      const GFileType type = g_file_info_get_file_type (info);
      if (type == G_FILE_TYPE_DIRECTORY)
        {
          if (g_file_info_get_is_symlink (info) || (excluded && traversal->files))
            continue;
          if (traversal->writer && !excluded)
            {
              g_autofree gchar *entry_name = g_strconcat (traversal->prefix, path, "/", NULL);
              const MeshZipEntry entry = { .name = entry_name, .source = absolute, .directory = TRUE };
              if (!write_entry (traversal->writer, &entry, NULL, error))
                return FALSE;
            }
          if (!traverse_directory (traversal, child, path, error))
            return FALSE;
        }
      else if (type == G_FILE_TYPE_REGULAR && !excluded)
        {
          if (traversal->files)
            g_ptr_array_add (traversal->files, g_steal_pointer (&path));
          else if (g_strcmp0 (absolute, traversal->skip_output) != 0 &&
                   g_strcmp0 (absolute, traversal->writer->temporary_path) != 0)
            {
              g_autofree gchar *entry_name = g_strconcat (traversal->prefix, path, NULL);
              const MeshZipEntry entry = { .name = entry_name, .source = absolute };
              if (!write_entry (traversal->writer, &entry, NULL, error))
                return FALSE;
              if (traversal->added)
                g_hash_table_add (traversal->added, g_steal_pointer (&entry_name));
            }
        }
    }
  return TRUE;
}

GPtrArray *
mesh_zip_collect_files (const gchar *directory, MeshPathFilter exclude, gpointer user_data, GError **error)
{
  g_autoptr (GFile) root = g_file_new_for_path (directory);
  g_autoptr (GPtrArray) files = g_ptr_array_new_with_free_func (g_free);
  ZipTraversal traversal = { .files = files, .exclude = exclude, .user_data = user_data };
  return traverse_directory (&traversal, root, "", error) ? g_steal_pointer (&files) : NULL;
}

gboolean
mesh_zip_compress_directory_with_files (const gchar *output, const gchar *directory, const gchar *prefix, MeshPathFilter exclude, gpointer user_data, const MeshZipEntry *files, guint count, GError **error)
{
  g_auto (ZipWriter) writer = { .fd = -1 };
  g_autoptr (GFile) root = g_file_new_for_path (directory);
  g_autofree gchar *path = mesh_fs_absolute (output);
  g_autofree gchar *entry_prefix = prefix && *prefix ? g_strconcat (prefix, "/", NULL) : g_strdup ("");
  g_autoptr (GHashTable) added = count ? g_hash_table_new_full (g_str_hash, g_str_equal, g_free, NULL) : NULL;
  ZipTraversal traversal = { .writer = &writer, .prefix = entry_prefix, .skip_output = path, .exclude = exclude, .user_data = user_data, .added = added };
  if (!writer_open (&writer, path, error) || !traverse_directory (&traversal, root, "", error))
    return FALSE;
  for (guint i = 0; i < count; ++i)
    {
      MeshZipEntry entry = files[i];
      if (entry.skip || (exclude && exclude (entry.name, user_data)))
        continue;
      g_autofree gchar *name = g_strconcat (entry_prefix, entry.name, NULL);
      if (g_hash_table_contains (added, name))
        continue;
      entry.name = name;
      if (!write_entry (&writer, &entry, NULL, error))
        return FALSE;
      g_hash_table_add (added, g_steal_pointer (&name));
    }
  return writer_commit (&writer, NULL, error);
}

gboolean
mesh_zip_compress_directory (const gchar *output, const gchar *directory, const gchar *prefix, MeshPathFilter exclude, gpointer user_data, GError **error)
{
  return mesh_zip_compress_directory_with_files (output, directory, prefix, exclude, user_data, NULL, 0, error);
}

static struct archive *
open_reader (const gchar *path, GError **error)
{
  g_autoptr (ZipReader) reader = archive_read_new ();
  archive_read_support_format_zip (reader);
#ifdef G_OS_WIN32
  g_autofree gunichar2 *wide_path = g_utf8_to_utf16 (path, -1, NULL, NULL, error);
  if (!wide_path)
    return NULL;
  const gint result = archive_read_open_filename_w (reader, (const wchar_t *) wide_path, 64 * 1024);
#else
  const gint result = archive_read_open_filename (reader, path, 64 * 1024);
#endif
  if (result != ARCHIVE_OK)
    {
      archive_error (reader, error);
      return NULL;
    }
  return g_steal_pointer (&reader);
}

static const gchar *
entry_name (struct archive_entry *entry)
{
  const gchar *utf8 = archive_entry_pathname_utf8 (entry);
  return utf8 ? utf8 : archive_entry_pathname (entry);
}

typedef struct
{
  gchar *path;
  GFile *temporary_file;
  gboolean directory;
} ExtractedEntry;

static void
extracted_entry_free (gpointer data)
{
  ExtractedEntry *entry = data;
  if (entry->temporary_file)
    g_file_delete (entry->temporary_file, NULL, NULL);
  g_clear_object (&entry->temporary_file);
  g_free (entry->path);
  g_free (entry);
}

static gboolean
extract_data (struct archive *reader, struct archive_entry *entry, GOutputStream *output, gint64 *remaining, GCancellable *cancellable, GError **error)
{
  gchar buffer[64 * 1024];
  const gchar *link = archive_entry_symlink (entry);
  for (;;)
    {
      if (g_cancellable_set_error_if_cancelled (cancellable, error))
        return FALSE;
      const la_ssize_t size = link ? (la_ssize_t) strlen (link) : archive_read_data (reader, buffer, sizeof (buffer));
      if (size < 0)
        return archive_error (reader, error);
      if (size == 0)
        return TRUE;
      if (*remaining >= 0 && size > *remaining)
        {
          g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_NO_SPACE, "ZIP exceeds the extraction limit");
          return FALSE;
        }
      if (*remaining >= 0)
        *remaining -= size;
      if (!g_output_stream_write_all (output, link ? link : buffer, size, NULL, cancellable, error))
        return FALSE;
      if (link)
        return TRUE;
    }
}

static gboolean
stage_entry (struct archive *reader, struct archive_entry *entry, ExtractedEntry *stage, gint64 *remaining, GCancellable *cancellable, GError **error)
{
  GFileIOStream *stream = NULL;
  stage->temporary_file = g_file_new_tmp ("meshmc-unzip-XXXXXX", &stream, error);
  if (!stage->temporary_file)
    return FALSE;

  g_autoptr (GFileIOStream) owned_stream = stream;
  GOutputStream *output = g_io_stream_get_output_stream (G_IO_STREAM (owned_stream));
  return extract_data (reader, entry, output, remaining, cancellable, error) &&
         g_io_stream_close (G_IO_STREAM (owned_stream), cancellable, error);
}

static gboolean
ensure_safe_path (GFile *root, GFile *path, gboolean directory, GError **error)
{
  if (!g_file_equal (root, path))
    {
      g_autoptr (GFile) parent = g_file_get_parent (path);
      if (!ensure_safe_path (root, parent, TRUE, error))
        return FALSE;
    }

  g_autoptr (GError) query_error = NULL;
  g_autoptr (GFileInfo) info = g_file_query_info (path, G_FILE_ATTRIBUTE_STANDARD_TYPE,
                                                  G_FILE_QUERY_INFO_NOFOLLOW_SYMLINKS, NULL, &query_error);
  if (!info)
    {
      if (!g_error_matches (query_error, G_IO_ERROR, G_IO_ERROR_NOT_FOUND))
        {
          g_propagate_error (error, g_steal_pointer (&query_error));
          return FALSE;
        }
      if (!directory)
        return TRUE;
      g_autofree gchar *native_path = g_file_get_path (path);
      return mesh_fs_ensure_directory (native_path, error);
    }
  const GFileType type = g_file_info_get_file_type (info);
  if (type == (directory ? G_FILE_TYPE_DIRECTORY : G_FILE_TYPE_REGULAR))
    return TRUE;

  g_autofree gchar *native_path = g_file_get_parse_name (path);
  g_set_error (error, G_IO_ERROR, G_IO_ERROR_NOT_SUPPORTED, "Cannot extract into %s", native_path);
  return FALSE;
}

static gboolean
deliver_entries (GPtrArray *stages, const gchar *directory, GError **error)
{
  g_autoptr (GFile) root = g_file_new_for_path (directory);
  for (guint i = 0; i < stages->len; ++i)
    {
      const ExtractedEntry *stage = g_ptr_array_index (stages, i);
      g_autoptr (GFile) destination = g_file_new_for_path (stage->path);
      if (!ensure_safe_path (root, destination, stage->directory, error))
        return FALSE;
    }
  for (guint i = 0; i < stages->len; ++i)
    {
      const ExtractedEntry *stage = g_ptr_array_index (stages, i);
      if (stage->directory)
        continue;
      g_autoptr (GFile) destination = g_file_new_for_path (stage->path);
      if (!g_file_move (stage->temporary_file, destination, G_FILE_COPY_OVERWRITE | G_FILE_COPY_NOFOLLOW_SYMLINKS,
                        NULL, NULL, NULL, error))
        return FALSE;
    }
  return TRUE;
}

static gboolean
count_entries (const gchar *path, guint *total, GCancellable *cancellable, GError **error)
{
  g_autoptr (ZipReader) reader = open_reader (path, error);
  if (!reader)
    return FALSE;
  struct archive_entry *entry;
  gint status;
  while ((status = archive_read_next_header (reader, &entry)) == ARCHIVE_OK)
    {
      if (g_cancellable_set_error_if_cancelled (cancellable, error))
        return FALSE;
      ++*total;
    }
  return status == ARCHIVE_EOF || archive_error (reader, error);
}

GPtrArray *
mesh_zip_extract_filtered (const gchar *archive_path, const gchar *prefix, const gchar *directory, gint64 limit, GCancellable *cancellable, MeshZipProgress progress, gpointer user_data, MeshPathFilter exclude, gpointer filter_data, GError **error)
{
  guint total = 0;
  if (progress && !count_entries (archive_path, &total, cancellable, error))
    return NULL;
  g_autoptr (ZipReader) reader = open_reader (archive_path, error);
  if (!reader)
    return NULL;

  if (!prefix)
    prefix = "";
  if (!directory || !*directory)
    directory = ".";
  gint64 remaining = limit;
  guint processed = 0;
  g_autoptr (GPtrArray) stages = g_ptr_array_new_with_free_func (extracted_entry_free);
  g_autoptr (GPtrArray) extracted = g_ptr_array_new_with_free_func (g_free);
  struct archive_entry *entry;
  gint status;
  while ((status = archive_read_next_header (reader, &entry)) == ARCHIVE_OK)
    {
      const gchar *name = entry_name (entry);
      if (progress)
        progress (name, processed++, total, user_data);
      if (g_cancellable_set_error_if_cancelled (cancellable, error))
        return NULL;
      if (!name || !g_str_has_prefix (name, prefix))
        continue;
      const gchar *relative = name + strlen (prefix);
      if (*relative && exclude && exclude (relative, filter_data))
        continue;
      const gboolean is_directory = archive_entry_filetype (entry) == AE_IFDIR || !*relative;
      if (*relative && !valid_entry_name (relative))
        {
          g_set_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_FILENAME, "ZIP entry leaves the extraction directory: %s", name);
          return NULL;
        }

      g_autofree gchar *target = mesh_fs_path_inside (directory, relative);
      if (!target)
        {
          g_set_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_FILENAME, "ZIP entry leaves the extraction directory: %s", name);
          return NULL;
        }
      ExtractedEntry *stage = g_new0 (ExtractedEntry, 1);
      stage->path = g_steal_pointer (&target);
      stage->directory = is_directory;
      g_ptr_array_add (stages, stage);
      if (!is_directory && !stage_entry (reader, entry, stage, &remaining, cancellable, error))
        return NULL;
      if (!is_directory || limit < 0)
        g_ptr_array_add (extracted, is_directory ? g_strconcat (stage->path, "/", NULL) : g_strdup (stage->path));
    }
  if (status != ARCHIVE_EOF)
    {
      archive_error (reader, error);
      return NULL;
    }
  if (g_cancellable_set_error_if_cancelled (cancellable, error) || !deliver_entries (stages, directory, error))
    return NULL;
  if (progress)
    progress (NULL, total, total, user_data);
  return g_steal_pointer (&extracted);
}

GPtrArray *
mesh_zip_extract (const gchar *archive_path, const gchar *prefix, const gchar *directory, gint64 limit, GCancellable *cancellable, MeshZipProgress progress, gpointer user_data, GError **error)
{
  return mesh_zip_extract_filtered (archive_path, prefix, directory, limit, cancellable, progress,
                                    user_data, NULL, NULL, error);
}

GPtrArray *
mesh_zip_list_entries (const gchar *archive_path, GError **error)
{
  g_autoptr (ZipReader) reader = open_reader (archive_path, error);
  if (!reader)
    return NULL;
  g_autoptr (GPtrArray) names = g_ptr_array_new_with_free_func (g_free);
  struct archive_entry *entry;
  gint status;
  while ((status = archive_read_next_header (reader, &entry)) == ARCHIVE_OK)
    {
      const gchar *name = entry_name (entry);
      if (name)
        g_ptr_array_add (names, g_strdup (name));
    }
  if (status != ARCHIVE_EOF)
    {
      archive_error (reader, error);
      return NULL;
    }
  return g_steal_pointer (&names);
}

GBytes *
mesh_zip_read_file (const gchar *archive_path, const gchar *name, gsize limit, gint64 *modified, GError **error)
{
  g_autoptr (ZipReader) reader = open_reader (archive_path, error);
  if (!reader)
    return NULL;
  struct archive_entry *entry;
  gint status;
  while ((status = archive_read_next_header (reader, &entry)) == ARCHIVE_OK)
    {
      if (g_strcmp0 (name, entry_name (entry)) != 0)
        continue;
      if (archive_entry_filetype (entry) != AE_IFREG || archive_entry_hardlink (entry))
        break;
      g_autoptr (GByteArray) bytes = g_byte_array_new ();
      guint8 buffer[16 * 1024];
      la_ssize_t length;
      while ((length = archive_read_data (reader, buffer, sizeof buffer)) > 0)
        {
          if ((gsize) length > MIN (limit, G_MAXUINT) - bytes->len)
            {
              g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_NO_SPACE, "ZIP entry exceeds the size limit");
              return NULL;
            }
          g_byte_array_append (bytes, buffer, (guint) length);
        }
      if (length < 0)
        {
          archive_error (reader, error);
          return NULL;
        }
      if (modified)
        *modified = archive_entry_mtime_is_set (entry) ? archive_entry_mtime (entry) : 0;
      return g_byte_array_free_to_bytes (g_steal_pointer (&bytes));
    }
  if (status != ARCHIVE_OK && status != ARCHIVE_EOF)
    archive_error (reader, error);
  else
    g_set_error (error, G_IO_ERROR, G_IO_ERROR_NOT_FOUND, "Regular ZIP entry %s was not found", name);
  return NULL;
}

gboolean
mesh_zip_extract_file (const gchar *archive_path, const gchar *name, const gchar *output, GError **error)
{
  g_autoptr (ZipReader) reader = open_reader (archive_path, error);
  if (!reader)
    return FALSE;

  struct archive_entry *entry;
  gint status;
  while ((status = archive_read_next_header (reader, &entry)) == ARCHIVE_OK)
    {
      if (g_strcmp0 (name, entry_name (entry)) != 0)
        continue;
      if (archive_entry_filetype (entry) == AE_IFDIR)
        return mesh_fs_ensure_directory (output, error);
      g_autoptr (GPtrArray) stages = g_ptr_array_new_with_free_func (extracted_entry_free);
      ExtractedEntry *stage = g_new0 (ExtractedEntry, 1);
      stage->path = mesh_fs_absolute (output);
      g_ptr_array_add (stages, stage);
      g_autofree gchar *parent = g_path_get_dirname (stage->path);
      gint64 remaining = -1;
      return stage_entry (reader, entry, stage, &remaining, NULL, error) && deliver_entries (stages, parent, error);
    }
  if (status != ARCHIVE_EOF)
    return archive_error (reader, error);
  g_set_error (error, G_IO_ERROR, G_IO_ERROR_NOT_FOUND, "ZIP entry %s was not found", name);
  return FALSE;
}

static gint
compare_prefixes (gconstpointer left, gconstpointer right)
{
  return g_strcmp0 (*(const gchar *const *) left, *(const gchar *const *) right);
}

GPtrArray *
mesh_zip_find_files (const gchar *archive_path, const gchar *name, const gchar *root, GError **error)
{
  g_autoptr (ZipReader) reader = open_reader (archive_path, error);
  if (!reader)
    return NULL;
  g_autoptr (GPtrArray) matched = g_ptr_array_new_with_free_func (g_free);
  g_autofree gchar *prefix = !root || !*root ? g_strdup ("") : g_str_has_suffix (root, "/") ? g_strdup (root)
                                                                                            : g_strconcat (root, "/", NULL);
  struct archive_entry *entry;
  gint status;
  while ((status = archive_read_next_header (reader, &entry)) == ARCHIVE_OK)
    {
      const gchar *path = entry_name (entry);
      if (!path || !g_str_has_prefix (path, prefix) || archive_entry_filetype (entry) == AE_IFDIR)
        continue;
      const gchar *slash = strrchr (path, '/');
      if (g_str_equal (name, slash ? slash + 1 : path))
        g_ptr_array_add (matched, g_strndup (path, slash ? slash - path + 1 : 0));
    }
  if (status != ARCHIVE_EOF)
    {
      archive_error (reader, error);
      return NULL;
    }

  g_ptr_array_sort (matched, compare_prefixes);
  g_autoptr (GPtrArray) folders = g_ptr_array_new_with_free_func (g_free);
  for (guint i = 0; i < matched->len; ++i)
    {
      const gchar *candidate = g_ptr_array_index (matched, i);
      if (folders->len && g_str_has_prefix (candidate, g_ptr_array_index (folders, folders->len - 1)))
        continue;
      g_ptr_array_add (folders, g_strdup (candidate));
    }
  return g_steal_pointer (&folders);
}

gchar *
mesh_zip_find_folder (const gchar *archive_path, const gchar *name, const gchar *root, GError **error)
{
  g_autoptr (GPtrArray) folders = mesh_zip_find_files (archive_path, name, root, error);
  return folders && folders->len ? g_strdup (g_ptr_array_index (folders, 0)) : NULL;
}

static gboolean
merge_zip (ZipWriter *writer, const gchar *source, GHashTable *added, gboolean base, GError **error)
{
  g_autoptr (ZipReader) reader = open_reader (source, error);
  if (!reader)
    return FALSE;
  struct archive_entry *entry;
  gint status;
  while ((status = archive_read_next_header (reader, &entry)) == ARCHIVE_OK)
    {
      const gchar *name = entry_name (entry);
      if (!valid_entry_name (name))
        {
          g_set_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_FILENAME, "Invalid JAR entry: %s", name);
          return FALSE;
        }
      if ((base && strstr (name, "META-INF")) || g_hash_table_contains (added, name))
        continue;
      g_hash_table_add (added, g_strdup (name));

      if (archive_write_header (writer->archive, entry) != ARCHIVE_OK)
        return archive_error (writer->archive, error);
      gchar buffer[64 * 1024];
      la_ssize_t count;
      while ((count = archive_read_data (reader, buffer, sizeof (buffer))) > 0)
        if (!write_data (writer->archive, buffer, count, error))
          return FALSE;
      if (count < 0)
        return archive_error (reader, error);
      if (archive_write_finish_entry (writer->archive) != ARCHIVE_OK)
        return archive_error (writer->archive, error);
    }
  return status == ARCHIVE_EOF || archive_error (reader, error);
}

gboolean
mesh_zip_create_modded_jar (const gchar *source, const gchar *output, const MeshJarMod *mods, guint length, GError **error)
{
  g_auto (ZipWriter) writer = { .fd = -1 };
  if (!writer_open (&writer, output, error))
    return FALSE;
  g_autoptr (GHashTable) added = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, NULL);
  for (guint i = length; i > 0; --i)
    {
      const MeshJarMod *mod = &mods[i - 1];
      if (!mod->enabled)
        continue;
      g_autofree gchar *name = g_path_get_basename (mod->path);
      const MeshZipEntry item = { .name = name, .source = mod->path };
      switch (mod->kind)
        {
        case MESH_JAR_MOD_ZIP:
          if (!merge_zip (&writer, mod->path, added, FALSE, error))
            return FALSE;
          break;
        case MESH_JAR_MOD_FILE:
          if (!write_entry (&writer, &item, NULL, error))
            return FALSE;
          g_hash_table_add (added, g_strdup (name));
          break;
        case MESH_JAR_MOD_DIRECTORY:
          {
            g_autoptr (GFile) folder = g_file_new_for_path (mod->path);
            g_autofree gchar *directory_name = g_strconcat (name, "/", NULL);
            const MeshZipEntry directory = { .name = directory_name, .source = mod->path, .directory = TRUE };
            ZipTraversal traversal = { .writer = &writer, .prefix = "", .added = added };
            if (!write_entry (&writer, &directory, NULL, error) ||
                !traverse_directory (&traversal, folder, name, error))
              return FALSE;
            break;
          }
        default:
          g_set_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT, "Unknown mod type for %s", mod->path);
          return FALSE;
        }
    }
  return merge_zip (&writer, source, added, TRUE, error) && writer_commit (&writer, NULL, error);
}
