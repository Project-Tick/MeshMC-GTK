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
#include "mesh-ftb-app-pages.h"
#include "mesh-pack-contents.h"

typedef struct
{
  gchar *directory, *minecraft, *loader, *version;
} InstallOptions;

static void
options_free (gpointer data)
{
  InstallOptions *options = data;
  g_free (options->directory);
  g_free (options->minecraft);
  g_free (options->loader);
  g_free (options->version);
  g_free (options);
}

static gboolean
excluded (const gchar *relative, gpointer data)
{
  GCancellable *cancel = data;
  const gchar *name = strrchr (relative, '/');
  name = name ? name + 1 : relative;
  return g_cancellable_is_cancelled (cancel) || g_str_equal (name, "instance.json") || g_str_equal (name, "version.json");
}

static gboolean
install (MeshInstanceTask *task, gpointer data, GCancellable *cancel, GError **error)
{
  InstallOptions *options = data;
  const MeshInstanceTaskOptions *target = mesh_instance_task_options (task);
  g_autofree gchar *game = g_build_filename (target->staging_path, ".minecraft", NULL);
  if (g_cancellable_set_error_if_cancelled (cancel, error) ||
      !mesh_fs_copy (options->directory, game, FALSE, excluded, cancel, error) ||
      g_cancellable_set_error_if_cancelled (cancel, error))
    return FALSE;
  g_autoptr (GHashTable) components = g_hash_table_new (g_str_hash, g_str_equal);
  g_hash_table_insert (components, "net.minecraft", options->minecraft);
  if (options->loader && options->version && *options->version)
    g_hash_table_insert (components, options->loader, options->version);
  MeshInstanceTaskOptions configured = *target;
  if (!target->icon || !*target->icon || g_str_equal (target->icon, "default"))
    configured.icon = "ftb_logo";
  mesh_instance_task_configure (task, &configured);
  return mesh_pack_write_profile (task, components, error);
}

MeshInstanceTask *
mesh_ftba_pack_install_new (const MeshFtbAppPack *pack)
{
  InstallOptions *options = g_new0 (InstallOptions, 1);
  *options = (InstallOptions){ g_strdup (pack->directory), g_strdup (pack->minecraft),
                               g_strdup (pack->loader_uid), g_strdup (pack->loader_version) };
  return mesh_pack_install_task_new (install, options, options_free);
}
