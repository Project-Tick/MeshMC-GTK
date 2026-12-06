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

#include "mesh-instance-import-task.h"

#include "mesh-flame-pack-manifest.h"
#include "mesh-ini-file.h"
#include "mesh-modrinth-pack-manifest.h"
#include "mesh-pack-contents.h"
#include "mesh-i18n.h"
#include "mesh-single-zip-pack-install-task.h"
#include "mesh-zip.h"

typedef struct
{
  MeshInstanceImportOptions options;
  GStrv strings;
} Import;

static void
import_free (gpointer data)
{
  Import *self = data;
  g_strfreev (self->strings);
  g_free (self);
}

typedef enum
{
  PACK_NATIVE,
  PACK_MODRINTH,
  PACK_CURSEFORGE,
  PACK_TECHNIC,
} PackFormat;

static gchar *
archive_root (GPtrArray *files, PackFormat *format)
{
  const struct
  {
    const gchar *name;
    PackFormat format;
  } markers[] = {
    { "instance.cfg", PACK_NATIVE },
    { "modrinth.index.json", PACK_MODRINTH },
    { "manifest.json", PACK_CURSEFORGE },
    { "bin/modpack.jar", PACK_TECHNIC },
    { "bin/version.json", PACK_TECHNIC },
  };
  const gchar *root = NULL;
  gsize root_length = 0;
  gsize root_depth = G_MAXSIZE;
  for (guint i = 0; i < files->len; ++i)
    {
      const gchar *entry = files->pdata[i];
      gsize length = strlen (entry);
      for (guint j = 0; j < G_N_ELEMENTS (markers); ++j)
        {
          const gchar *name = markers[j].name;
          if (!g_str_has_suffix (entry, name))
            continue;
          gsize prefix = length - strlen (name);
          if (prefix && entry[prefix - 1] != '/')
            continue;
          gsize depth = 0;
          for (gsize k = 0; k < prefix; ++k)
            depth += entry[k] == '/';
          if (depth < root_depth || (depth == root_depth && markers[j].format < *format))
            {
              root = entry;
              root_length = prefix;
              root_depth = depth;
              *format = markers[j].format;
            }
        }
    }
  return root ? g_strndup (root, root_length) : NULL;
}

static gboolean
apply_source (const MeshInstanceImportOptions *options, const gchar *stage, GError **error)
{
  g_autofree gchar *path = g_build_filename (stage, "instance.cfg", NULL);
  g_autoptr (GHashTable) ini = mesh_ini_read (path, error);
  if (!ini)
    return FALSE;
  if (!g_hash_table_contains (ini, "PackProvider"))
    return TRUE;
  g_hash_table_replace (ini, g_strdup ("PackSourceUrl"), g_strdup (options->source));
  if (!*options->provider || g_strcmp0 (g_hash_table_lookup (ini, "PackProvider"), options->provider) != 0)
    return mesh_ini_write (ini, path, error);
  const gchar *fields[] = { "PackId", "PackSlug", "PackName", "PackVersionId", "PackVersionLabel", "PackIconUrl", "PackSourceUrl" };
  const gchar *values[] = { options->pack_id, options->pack_slug, options->pack_name, options->version_id, options->version_label, options->icon_url, options->source };
  for (guint i = 0; i < G_N_ELEMENTS (fields); ++i)
    if (values[i] && *values[i])
      g_hash_table_replace (ini, g_strdup (fields[i]), g_strdup (values[i]));
  return mesh_ini_write (ini, path, error);
}

static gboolean
execute (MeshInstanceTask *task, gpointer data, GCancellable *cancel, GError **error)
{
  const MeshInstanceImportOptions *options = &((const Import *) data)->options;
  const MeshInstanceTaskOptions *stage = mesh_instance_task_options (task);
  const gchar *archive = options->source;
  g_autofree gchar *download = NULL;
  g_autofree gchar *local = NULL;
  if (g_str_has_prefix (archive, "https://") || g_str_has_prefix (archive, "http://"))
    {
      download = g_build_filename (stage->staging_path, ".import.zip", NULL);
      if (!mesh_pack_download_archive (task, archive, download, cancel, error))
        return FALSE;
      archive = download;
    }
  else if (g_str_has_prefix (archive, "file:"))
    {
      local = g_filename_from_uri (archive, NULL, error);
      if (!local)
        return FALSE;
      archive = local;
    }
  mesh_pack_report_progress (task, C_ ("InstanceImportTask|", "Extracting modpack"), NULL, 0, 0);
  g_autoptr (GPtrArray) files = mesh_zip_list_entries (archive, error);
  if (!files)
    return FALSE;
  PackFormat format = PACK_NATIVE;
  g_autofree gchar *prefix = archive_root (files, &format);
  if (!prefix)
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "Archive does not contain a recognized modpack");
      return FALSE;
    }
  const gint64 limit = G_GINT64_CONSTANT (16) << 30;
  if (format == PACK_NATIVE)
    {
      g_autoptr (GPtrArray) extracted = mesh_zip_extract (archive, prefix, stage->staging_path, limit, cancel, NULL, NULL, error);
      return extracted && (!download || mesh_fs_remove (download, error)) &&
             mesh_instance_task_write_config (task, NULL,
                                              MESH_INSTANCE_CONFIG_RESET_PLAYTIME | MESH_INSTANCE_CONFIG_KEEP_ARCHIVE_ICON, error);
    }
  g_autofree gchar *subdir = NULL;
  g_autofree gchar *inner = NULL;
  if (*prefix)
    {
      subdir = g_build_filename (stage->staging_path, ".import-tree", NULL);
      inner = g_build_filename (stage->staging_path, ".import-inner.zip", NULL);
      g_autoptr (GPtrArray) extracted = mesh_zip_extract (archive, prefix, subdir, limit, cancel, NULL, NULL, error);
      if (!extracted || !mesh_zip_compress_directory (inner, subdir, NULL, NULL, NULL, error) ||
          !mesh_fs_remove (subdir, error))
        return FALSE;
      archive = inner;
    }
  gboolean allow_shipped = options->allow_external_files || (options->trusted_source && !mesh_pack_has_prompt (task));
  g_autoptr (MeshInstanceTask) child = NULL;
  switch (format)
    {
    case PACK_MODRINTH:
      child = mesh_modrinth_pack_install_new (archive, options->pack_id, options->version_id, options->allow_external_files, allow_shipped);
      break;
    case PACK_CURSEFORGE:
      child = mesh_flame_pack_install_new (archive, options->pack_id, options->version_id, options->include_optional, allow_shipped, options->allow_external_files, options->manual_downloads);
      break;
    case PACK_TECHNIC:
      child = mesh_technic_zip_install_new (archive, NULL);
      break;
    case PACK_NATIVE:
      g_assert_not_reached ();
    }
  mesh_instance_task_configure (child, stage);
  mesh_pack_inherit_prompt (child, task);
  return MESH_INSTANCE_TASK_GET_CLASS (child)->execute (child, cancel, error) &&
         (!inner || mesh_fs_remove (inner, error)) && (!download || mesh_fs_remove (download, error)) &&
         apply_source (options, stage->staging_path, error);
}

MeshInstanceTask *
mesh_instance_import_task_new (const MeshInstanceImportOptions *options)
{
  g_return_val_if_fail (options && options->source && *options->source, NULL);
  Import *self = g_new0 (Import, 1);
  self->options = *options;
  const gchar *values[] = { options->source, options->provider, options->pack_id, options->pack_slug,
                            options->pack_name, options->version_id, options->version_label, options->icon_url, options->manual_downloads };
  const gchar **destinations[] = { &self->options.source, &self->options.provider, &self->options.pack_id, &self->options.pack_slug,
                                   &self->options.pack_name, &self->options.version_id, &self->options.version_label,
                                   &self->options.icon_url, &self->options.manual_downloads };
  self->strings = g_new0 (gchar *, G_N_ELEMENTS (values) + 1);
  for (guint i = 0; i < G_N_ELEMENTS (values); ++i)
    *destinations[i] = self->strings[i] = g_strdup (values[i] ? values[i] : "");
  return mesh_pack_install_task_new (execute, self, import_free);
}
