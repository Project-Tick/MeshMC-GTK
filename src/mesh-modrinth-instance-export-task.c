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

#include "mesh-modrinth-instance-export-task.h"
#include "mesh-modrinth-pack-export-task.h"

typedef struct
{
  MeshModrinthInstanceExportOptions options;
  gchar *datapacks;
} Filter;

static void
filter_free (gpointer data)
{
  Filter *filter = data;
  if (filter->options.pack.filter_destroy)
    filter->options.pack.filter_destroy (filter->options.pack.filter_data);
  g_free (filter->datapacks);
  g_free (filter);
}

static gboolean
in_folder (const gchar *path, const gchar *folder)
{
  const gsize len = strlen (folder);
  return g_str_has_prefix (path, folder) && (path[len] == '\0' || path[len] == '/');
}

static gboolean
exclude (const gchar *path, gpointer data)
{
  Filter *filter = data;
  const MeshModrinthInstanceExportOptions *options = &filter->options;
  if (options->pack.exclude && options->pack.exclude (path, options->pack.filter_data))
    return TRUE;
  if (in_folder (path, "mods"))
    return FALSE;
  if (options->include_game_config && g_str_equal (path, "options.txt"))
    return FALSE;
  if (options->include_mod_configs && in_folder (path, "config"))
    return FALSE;
  if (options->include_resource_packs && in_folder (path, "resourcepacks"))
    return FALSE;
  if (options->include_shader_packs && in_folder (path, "shaderpacks"))
    return FALSE;
  if (filter->datapacks)
    {
      if (in_folder (path, filter->datapacks))
        return FALSE;
      gsize length = strlen (path);
      if (g_str_has_prefix (filter->datapacks, path) && filter->datapacks[length] == '/')
        return FALSE;
    }
  return TRUE;
}

MeshTask *
mesh_modrinth_instance_export_new (const MeshModrinthInstanceExportOptions *options)
{
  g_return_val_if_fail (options && options->pack.instance_root && options->pack.game_root && options->pack.output, NULL);
  Filter *filter = g_new0 (Filter, 1);
  filter->options = *options;
  filter->datapacks = mesh_pack_contents_normalize (options->datapacks_path);
  MeshPackExportOptions pack = options->pack;
  pack.exclude = exclude;
  pack.filter_data = filter;
  pack.filter_destroy = filter_free;
  return mesh_modrinth_pack_export_new (&pack);
}
