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

#include "mesh-solder-pack-install-task.h"
#include "mesh-solder-pack-manifest.h"
#include "mesh-technic-pack-processor.h"
#include "mesh-zip.h"

static gboolean
install (MeshInstanceTask *task, gpointer data, GCancellable *cancel, GError **error)
{
  const gchar *const *options = data;
  g_autofree gchar *version = g_uri_escape_string (options[1], NULL, FALSE);
  g_autofree gchar *url = g_strconcat (options[0], g_str_has_suffix (options[0], "/") ? "" : "/", version, NULL);
  g_autoptr (GBytes) response = mesh_pack_fetch_bytes (url, FALSE, cancel, error);
  g_autoptr (MeshSolderBuild) build = response ? mesh_solder_build_parse (response, error) : NULL;
  if (!build)
    return FALSE;
  const gchar *stage = mesh_instance_task_options (task)->staging_path;
  g_autofree gchar *game = g_build_filename (stage, ".minecraft", NULL);
  g_autofree gchar *archive = g_build_filename (stage, ".solder.zip", NULL);
  for (guint i = 0; i < build->mods->len; ++i)
    {
      const MeshSolderMod *mod = build->mods->pdata[i];
      const MeshNetValidation validation = { .algorithm = G_CHECKSUM_MD5, .expected_digest = *mod->md5 ? mod->md5 : NULL };
      if (!mesh_pack_download_file (mod->uri, NULL, archive, &validation, cancel, error))
        return FALSE;
      g_autoptr (GPtrArray) files = mesh_zip_extract (archive, NULL, game, G_GINT64_CONSTANT (16) << 30, cancel, NULL, NULL, error);
      if (!files || !mesh_fs_remove (archive, error))
        return FALSE;
    }
  return mesh_technic_configure_pack (task, *build->minecraft ? build->minecraft : options[2], TRUE, error) &&
         mesh_pack_record_source (task, "technic", NULL, NULL, options[1], options[1], url, error) &&
         mesh_pack_record_contents (task, error);
}

MeshInstanceTask *
mesh_solder_install_new (const gchar *endpoint, const gchar *version, const gchar *minecraft)
{
  gchar **options = g_new0 (gchar *, 4);
  options[0] = g_strdup (endpoint);
  options[1] = g_strdup (version);
  options[2] = g_strdup (minecraft);
  return mesh_pack_install_task_new (install, options, (GDestroyNotify) g_strfreev);
}
