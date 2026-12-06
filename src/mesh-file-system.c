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

#include "mesh-file-system.h"

#include <errno.h>
#include <string.h>

#include <glib/gstdio.h>

GBytes *
mesh_fs_read (const gchar *path, GError **error)
{
  gchar *data;
  gsize size;
  if (!g_file_get_contents (path, &data, &size, error))
    return NULL;
  return g_bytes_new_take (data, size);
}

GBytes *
mesh_fs_read_limited (GFile *file, gsize limit, GCancellable *cancel, GError **error)
{
  g_autoptr (GFileInfo) info = g_file_query_info (file, G_FILE_ATTRIBUTE_STANDARD_TYPE,
                                                  G_FILE_QUERY_INFO_NOFOLLOW_SYMLINKS, cancel, error);
  if (!info)
    return NULL;
  if (g_file_info_get_file_type (info) != G_FILE_TYPE_REGULAR)
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_FILENAME, "Expected a regular file");
      return NULL;
    }
  g_autoptr (GFileInputStream) stream = g_file_read (file, cancel, error);
  if (!stream)
    return NULL;
  g_autoptr (GByteArray) buffer = g_byte_array_new ();
  guint8 chunk[16 * 1024];
  for (;;)
    {
      const gssize count = g_input_stream_read (G_INPUT_STREAM (stream), chunk, sizeof (chunk), cancel, error);
      if (count < 0)
        return NULL;
      if (!count)
        return g_byte_array_free_to_bytes (g_steal_pointer (&buffer));
      if ((gsize) count > limit - buffer->len)
        {
          g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_NO_SPACE, "File exceeds the size limit");
          return NULL;
        }
      g_byte_array_append (buffer, chunk, count);
    }
}

gboolean
mesh_fs_ensure_directory (const gchar *path, GError **error)
{
  if (g_mkdir_with_parents (path, 0777) == 0)
    return TRUE;
  const gint code = errno;
  g_set_error (error, G_IO_ERROR, g_io_error_from_errno (code), "%s: %s", path, g_strerror (code));
  return FALSE;
}

gboolean
mesh_fs_ensure_parent (const gchar *path, GError **error)
{
  g_autofree gchar *directory = g_path_get_dirname (path);
  return mesh_fs_ensure_directory (directory, error);
}

gboolean
mesh_fs_write (const gchar *path, GBytes *data, GError **error)
{
  gsize size;
  const gchar *contents = g_bytes_get_data (data, &size);
  if (size > G_MAXSSIZE)
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT, "File data is too large");
      return FALSE;
    }
  return mesh_fs_ensure_parent (path, error) &&
         g_file_set_contents_full (path, contents ? contents : "", size,
                                   G_FILE_SET_CONTENTS_CONSISTENT, 0666, error);
}

gboolean
mesh_fs_touch (const gchar *path, GError **error)
{
  g_autoptr (GFile) file = g_file_new_for_path (path);
  g_autoptr (GFileInfo) info = g_file_info_new ();
  const gint64 now = g_get_real_time ();
  g_file_info_set_attribute_uint64 (info, G_FILE_ATTRIBUTE_TIME_MODIFIED, now / G_USEC_PER_SEC);
  g_file_info_set_attribute_uint64 (info, G_FILE_ATTRIBUTE_TIME_ACCESS, now / G_USEC_PER_SEC);
  return g_file_set_attributes_from_info (file, info, G_FILE_QUERY_INFO_NONE, NULL, error);
}

static gboolean
copy_entry (GFile *src, GFile *dst, const gchar *relative, gboolean follow_links, MeshPathFilter exclude, gpointer user_data, GHashTable *ancestors, GError **error)
{
  const GFileQueryInfoFlags query = follow_links ? G_FILE_QUERY_INFO_NONE : G_FILE_QUERY_INFO_NOFOLLOW_SYMLINKS;
  g_autoptr (GFileInfo) info = g_file_query_info (src, "standard::type,standard::symlink-target,id::file",
                                                  query, NULL, error);
  if (!info)
    return FALSE;

  g_autofree gchar *destination = g_file_get_path (dst);
  const GFileType type = g_file_info_get_file_type (info);
  if (type == G_FILE_TYPE_REGULAR)
    return mesh_fs_ensure_parent (destination, error) &&
           g_file_copy (src, dst, G_FILE_COPY_NONE, NULL, NULL, NULL, error);

  if (!follow_links && type == G_FILE_TYPE_SYMBOLIC_LINK)
    {
      g_autoptr (GFile) parent = g_file_get_parent (src);
      g_autofree gchar *parent_path = g_file_get_path (parent);
      g_autofree gchar *target = g_canonicalize_filename (g_file_info_get_symlink_target (info), parent_path);
      return mesh_fs_ensure_parent (destination, error) && g_file_make_symbolic_link (dst, target, NULL, error);
    }

  if (type != G_FILE_TYPE_DIRECTORY)
    {
      g_set_error (error, G_IO_ERROR, G_IO_ERROR_NOT_SUPPORTED, "Unsupported file type while copying %s", relative);
      return FALSE;
    }
  const gchar *identity = g_file_info_get_attribute_string (info, G_FILE_ATTRIBUTE_ID_FILE);
  if (identity && g_hash_table_contains (ancestors, identity))
    {
      g_set_error (error, G_IO_ERROR, G_IO_ERROR_WOULD_RECURSE, "Directory loop at %s", relative);
      return FALSE;
    }

  if (!mesh_fs_ensure_directory (destination, error))
    return FALSE;
  g_autoptr (GFileEnumerator) entries = g_file_enumerate_children (src, G_FILE_ATTRIBUTE_STANDARD_NAME, query, NULL, error);
  if (!entries)
    return FALSE;
  if (identity)
    g_hash_table_add (ancestors, (gpointer) identity);

  gboolean ok = TRUE;
  GFileInfo *child_info;
  GFile *child;
  for (;;)
    {
      ok = g_file_enumerator_iterate (entries, &child_info, &child, NULL, error);
      if (!ok || !child)
        break;
      const gchar *name = g_file_info_get_name (child_info);
      g_autofree gchar *child_relative = g_build_path ("/", relative, name, NULL);
      if (exclude && exclude (child_relative, user_data))
        continue;
      g_autoptr (GFile) child_dst = g_file_get_child (dst, name);
      ok = copy_entry (child, child_dst, child_relative, follow_links, exclude, user_data, ancestors, error);
      if (!ok)
        break;
    }
  if (identity)
    g_hash_table_remove (ancestors, identity);
  return ok;
}

gboolean
mesh_fs_copy (const gchar *source, const gchar *destination, gboolean follow_links, MeshPathFilter exclude, gpointer user_data, GError **error)
{
  g_autoptr (GFile) src = g_file_new_for_path (source);
  g_autoptr (GFile) dst = g_file_new_for_path (destination);
  if (g_file_equal (src, dst) || g_file_has_prefix (dst, src))
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_WOULD_RECURSE, "Cannot copy into the source directory");
      return FALSE;
    }
#ifdef G_OS_WIN32
  follow_links = TRUE;
#endif
  g_autoptr (GHashTable) ancestors = g_hash_table_new (g_str_hash, g_str_equal);
  return copy_entry (src, dst, "", follow_links, exclude, user_data, ancestors, error);
}

static gboolean
remove_file (GFile *file, GError **error)
{
  g_autoptr (GError) query_error = NULL;
  const GFileQueryInfoFlags flags = G_FILE_QUERY_INFO_NOFOLLOW_SYMLINKS;
  g_autoptr (GFileInfo) info = g_file_query_info (file, G_FILE_ATTRIBUTE_STANDARD_TYPE, flags, NULL, &query_error);
  if (!info)
    {
      if (g_error_matches (query_error, G_IO_ERROR, G_IO_ERROR_NOT_FOUND))
        return TRUE;
      g_propagate_error (error, g_steal_pointer (&query_error));
      return FALSE;
    }
  if (g_file_info_get_file_type (info) == G_FILE_TYPE_DIRECTORY)
    {
      g_autoptr (GFileEnumerator) entries = g_file_enumerate_children (file, G_FILE_ATTRIBUTE_STANDARD_NAME,
                                                                       flags, NULL, error);
      if (!entries)
        return FALSE;
      GFile *child;
      for (;;)
        {
          if (!g_file_enumerator_iterate (entries, NULL, &child, NULL, error))
            return FALSE;
          if (!child)
            break;
          if (!remove_file (child, error))
            return FALSE;
        }
    }
  return g_file_delete (file, NULL, error);
}

gboolean
mesh_fs_remove (const gchar *path, GError **error)
{
  g_autoptr (GFile) file = g_file_new_for_path (path);
  return remove_file (file, error);
}

gchar *
mesh_fs_combine (const gchar *left, const gchar *right)
{
  if (!*left || !*right)
    return g_strdup (*left ? left : right);
  g_autofree gchar *joined = g_build_filename (left, right, NULL);
#ifdef G_OS_WIN32
  for (gchar *p = joined; *p; ++p)
    if (*p == '\\')
      *p = '/';
#endif
  if (g_path_is_absolute (joined))
    return g_canonicalize_filename (joined, NULL);

  g_auto (GStrv) parts = g_strsplit (joined, "/", -1);
  g_autoptr (GPtrArray) cleaned = g_ptr_array_new ();
  for (gchar **part = parts; *part; ++part)
    {
      if (!**part || g_str_equal (*part, "."))
        continue;
      if (g_str_equal (*part, "..") && cleaned->len &&
          !g_str_equal (g_ptr_array_index (cleaned, cleaned->len - 1), ".."))
        g_ptr_array_set_size (cleaned, cleaned->len - 1);
      else
        g_ptr_array_add (cleaned, *part);
    }
  if (!cleaned->len)
    return g_strdup (".");
  g_ptr_array_add (cleaned, NULL);
  return g_strjoinv ("/", (gchar **) cleaned->pdata);
}

gchar *
mesh_fs_absolute (const gchar *path)
{
  return g_canonicalize_filename (path, NULL);
}

gchar *
mesh_fs_path_inside (const gchar *directory, const gchar *relative)
{
  g_autofree gchar *root = mesh_fs_absolute (directory);
  g_autofree gchar *path = g_canonicalize_filename (relative, root);
  g_autoptr (GFile) root_file = g_file_new_for_path (root);
  g_autoptr (GFile) child_file = g_file_new_for_path (path);
  if (!g_file_equal (root_file, child_file) && !g_file_has_prefix (child_file, root_file))
    return NULL;
  return g_steal_pointer (&path);
}

gchar *
mesh_fs_resolve_executable (const gchar *path)
{
  return *path ? g_find_program_in_path (path) : NULL;
}

gchar *
mesh_fs_normalize (const gchar *path)
{
  g_autofree gchar *absolute = mesh_fs_absolute (path);
  g_autofree gchar *cwd = g_get_current_dir ();
  if (g_str_equal (cwd, absolute))
    return g_strdup (".");
  g_autoptr (GFile) root = g_file_new_for_path (cwd);
  g_autoptr (GFile) child = g_file_new_for_path (absolute);
  gchar *relative = g_file_get_relative_path (root, child);
  return relative ? relative : g_steal_pointer (&absolute);
}

gchar *
mesh_fs_clean_filename (const gchar *name, gunichar replacement)
{
  GString *result = g_string_new (NULL);
  for (const gchar *p = name; *p; p = g_utf8_next_char (p))
    {
      const gunichar c = g_utf8_get_char (p);
      g_string_append_unichar (result, c < 128 && strchr ("\"\\/?<>:;*|!+\r\n", c) ? replacement : c);
    }
  return g_string_free_and_steal (result);
}

gchar *
mesh_fs_unique_directory_name (const gchar *name, const gchar *directory)
{
  g_autofree gchar *cleaned = mesh_fs_clean_filename (name, '-');
  for (guint i = 0; i <= 9000; ++i)
    {
      g_autofree gchar *candidate = i ? g_strdup_printf ("%s%u", cleaned, i) : g_strdup (cleaned);
      g_autofree gchar *path = g_build_filename (directory ? directory : ".", candidate, NULL);
      if (!g_file_test (path, G_FILE_TEST_EXISTS | G_FILE_TEST_IS_SYMLINK))
        return g_steal_pointer (&candidate);
    }
  return NULL;
}

gboolean
mesh_fs_java_path_problem (const gchar *path)
{
  g_autofree gchar *absolute = mesh_fs_absolute (path);
  return strchr (absolute, '!') != NULL;
}

const gchar *
mesh_fs_desktop_directory (void)
{
  return g_get_user_special_dir (G_USER_DIRECTORY_DESKTOP);
}

gboolean
mesh_fs_create_shortcut (const gchar *directory, const gchar *target, const gchar *const *args, const gchar *name, const gchar *icon, GError **error)
{
#if defined(__linux__) || defined(__FreeBSD__)
  g_autofree gchar *filename = g_strconcat (name, ".desktop", NULL);
  g_autofree gchar *path = g_build_filename (directory, filename, NULL);
  g_autoptr (GString) exec = g_string_new (target);
  for (const gchar *const *arg = args; arg && *arg; ++arg)
    {
      g_autofree gchar *quoted = g_shell_quote (*arg);
      g_string_append_printf (exec, " %s", quoted);
    }
  g_autofree gchar *contents = g_strdup_printf ("[Desktop Entry]\nType=Application\nTryExec=%s\n"
                                                "Exec=%s\nName=%s\nIcon=%s\n",
                                                target, exec->str, name, icon);
  if (!g_file_set_contents_full (path, contents, -1, G_FILE_SET_CONTENTS_CONSISTENT, 0666, error))
    return FALSE;
  GStatBuf info;
  if (g_stat (path, &info) == 0 && g_chmod (path, (info.st_mode & 0777) | 0111) == 0)
    return TRUE;
  const gint code = errno;
  g_set_error (error, G_IO_ERROR, g_io_error_from_errno (code), "%s: %s", path, g_strerror (code));
  return FALSE;
#else
  (void) directory;
  (void) target;
  (void) args;
  (void) name;
  (void) icon;
  g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_NOT_SUPPORTED, "Desktop shortcuts are unsupported");
  return FALSE;
#endif
}
