#include <errno.h>

#include "mesh-zip.h"
#include "mesh-json-format.h"
#include "mesh-theme.h"

#define THEME_ARCHIVE_LIMIT (50 * 1024 * 1024)

void
mesh_theme_archive_free (MeshThemeArchive *archive)
{
  if (!archive)
    return;
  g_free (archive->id);
  g_free (archive->prefix);
  g_free (archive);
}

static gboolean
valid_id (const gchar *id)
{
  return mesh_meta_valid_segment (id) && *id != '.';
}

MeshThemeArchive *
mesh_theme_archive_inspect (const gchar *archive, GError **error)
{
  g_autoptr (GPtrArray) files = mesh_zip_list_entries (archive, NULL);
  if (!files)
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, mesh_tr_context ("ThemeArchive|", "It isn't a zip file, or it can't be read."));
      return NULL;
    }
  g_autoptr (MeshThemeArchive) found = NULL;
  for (guint i = 0; i < files->len; ++i)
    {
      const gchar *path = files->pdata[i];
      const gchar *slash = strchr (path, '/');
      const gchar *file = slash ? slash + 1 : path;
      if (strchr (file, '/') || (g_strcmp0 (file, "theme.json") && g_strcmp0 (file, "index.theme")))
        continue;
      if (found)
        {
          g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, mesh_tr_context ("ThemeArchive|", "It holds more than one theme. Import them one at a time."));
          return NULL;
        }
      found = g_new0 (MeshThemeArchive, 1);
      found->kind = g_str_equal (file, "theme.json") ? MESH_THEME_COLORS : MESH_THEME_ICONS;
      found->prefix = slash ? g_strndup (path, slash - path + 1) : NULL;
      found->id = slash ? g_strndup (path, slash - path) : g_path_get_basename (archive);
      if (!slash)
        {
          gchar *extension = strrchr (found->id, '.');
          if (extension && extension != found->id)
            *extension = '\0';
        }
    }
  if (!found)
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA,
        mesh_tr_context ("ThemeArchive|", "It has no theme.json (a theme) or index.theme (an icon theme), at the top or in a folder."));
      return NULL;
    }
  if (!valid_id (found->id))
    {
      g_autofree gchar *message = mesh_tr_format ("ThemeArchive|", "The theme's folder name \"%1\" can't be used.",
        (const gchar *[]) { found->id, NULL });
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_FILENAME, message);
      return NULL;
    }
  return g_steal_pointer (&found);
}

static gboolean
valid_contents (const gchar *staged, MeshThemeKind kind, GError **error)
{
  if (kind == MESH_THEME_COLORS)
    {
      g_autoptr (MeshThemeEntry) entry = mesh_custom_theme_load (staged);
      if (!entry || entry->error)
        {
          g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, entry ? entry->error : mesh_tr_context ("ThemeArchive|", "The theme can't be imported."));
          return FALSE;
        }
      return TRUE;
    }
  g_autofree gchar *index = g_build_filename (staged, "index.theme", NULL);
  g_autoptr (GKeyFile) ini = g_key_file_new ();
  if (!g_key_file_load_from_file (ini, index, G_KEY_FILE_NONE, error))
    return FALSE;
  g_autofree gchar *name = g_key_file_get_string (ini, "Icon Theme", "Name", error);
  if (name && !*name)
    g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "Empty icon theme name");
  return name && *name;
}

gboolean
mesh_theme_archive_install (const gchar *archive, const MeshThemeArchive *contents, const gchar *folder,
                            gboolean replace, GError **error)
{
  if (!valid_id (contents->id))
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_FILENAME, "Invalid theme folder");
      return FALSE;
    }
  if (!mesh_fs_ensure_directory (folder, error))
    return FALSE;
  g_autofree gchar *parent = g_path_get_dirname (folder);
  g_autofree gchar *temporary = g_build_filename (parent, ".theme-import-XXXXXX", NULL);
  if (!g_mkdtemp (temporary))
    {
      gint code = errno;
      g_set_error_literal (error, G_IO_ERROR, g_io_error_from_errno (code), mesh_tr_context ("ThemeArchive|", "A temporary folder can't be created."));
      return FALSE;
    }
  g_autofree gchar *staged = g_build_filename (temporary, contents->id, NULL);
  g_autoptr (GPtrArray) files = mesh_zip_extract (archive, contents->prefix, staged, THEME_ARCHIVE_LIMIT, NULL, NULL, NULL, error);
  gboolean ok = FALSE;
  gboolean preserve_temporary = FALSE;
  if (files && valid_contents (staged, contents->kind, error))
    {
      g_autofree gchar *target_path = g_build_filename (folder, contents->id, NULL);
      g_autofree gchar *backup_path = g_build_filename (temporary, ".previous", NULL);
      g_autoptr (GFile) target = g_file_new_for_path (target_path);
      g_autoptr (GFile) incoming = g_file_new_for_path (staged);
      g_autoptr (GFile) backup = g_file_new_for_path (backup_path);
      const GFileCopyFlags flags = G_FILE_COPY_NOFOLLOW_SYMLINKS | G_FILE_COPY_NO_FALLBACK_FOR_MOVE;
      GFileType existing = g_file_query_file_type (target, G_FILE_QUERY_INFO_NOFOLLOW_SYMLINKS, NULL);
      gboolean moved = FALSE;
      if (existing != G_FILE_TYPE_UNKNOWN && (!replace || existing != G_FILE_TYPE_DIRECTORY))
        g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_EXISTS, mesh_tr_context ("ThemeArchive|", "A theme with that name already exists."));
      else
        {
          moved = existing == G_FILE_TYPE_DIRECTORY && g_file_move (target, backup, flags, NULL, NULL, NULL, error);
          if (moved || existing == G_FILE_TYPE_UNKNOWN)
            ok = g_file_move (incoming, target, flags, NULL, NULL, NULL, error);
          if (moved && !ok && !g_file_move (backup, target, flags, NULL, NULL, NULL, NULL))
            {
              preserve_temporary = TRUE;
              if (error && *error)
                g_prefix_error (error, "Previous theme retained at %s. ", backup_path);
            }
        }
    }
  if (!preserve_temporary)
    mesh_fs_remove (temporary, NULL);
  return ok;
}

gboolean
mesh_theme_archive_export (const gchar *folder, const gchar *archive, GError **error)
{
  g_autofree gchar *id = g_path_get_basename (folder);
  return mesh_zip_compress_directory (archive, folder, id, NULL, NULL, error);
}
