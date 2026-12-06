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

#include "mesh-single-zip-pack-install-task.h"
#include "mesh-technic-pack-processor.h"
#include "mesh-zip.h"

static gboolean
install (MeshInstanceTask *task, gpointer data, GCancellable *cancel, GError **error)
{
  const gchar *const *options = data;
  const gchar *source = options[0];
  const gchar *stage = mesh_instance_task_options (task)->staging_path;
  g_autofree gchar *download = NULL;
  if (g_str_has_prefix (source, "https://") || g_str_has_prefix (source, "http://"))
    {
      download = g_build_filename (stage, ".technic.zip", NULL);
      if (!mesh_pack_download_file (source, NULL, download, NULL, cancel, error))
        return FALSE;
    }
  g_autofree gchar *game = g_build_filename (stage, ".minecraft", NULL);
  g_autoptr (GPtrArray) entries = mesh_zip_extract (download ? download : source, NULL, game, G_GINT64_CONSTANT (16) << 30, cancel, NULL, NULL, error);
  return entries && (!download || mesh_fs_remove (download, error)) &&
         mesh_technic_configure_pack (task, options[1], FALSE, error) &&
         mesh_pack_record_source (task, "technic", NULL, NULL, NULL, NULL, source, error) &&
         mesh_pack_record_contents (task, error);
}

MeshInstanceTask *
mesh_technic_zip_install_new (const gchar *archive, const gchar *minecraft)
{
  gchar **options = g_new0 (gchar *, 3);
  options[0] = g_strdup (archive);
  options[1] = g_strdup (minecraft);
  return mesh_pack_install_task_new (install, options, (GDestroyNotify) g_strfreev);
}
