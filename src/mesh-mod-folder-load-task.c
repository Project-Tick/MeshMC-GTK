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

#include "mesh-mod-folder-load-task.h"

#include "mesh-local-mod-parse-task.h"

static gint
compare_names (gconstpointer left, gconstpointer right)
{
  MeshMod *a = *(MeshMod *const *) left;
  MeshMod *b = *(MeshMod *const *) right;
  g_autofree gchar *first = g_ascii_strdown (mesh_mod_id (a), -1);
  g_autofree gchar *second = g_ascii_strdown (mesh_mod_id (b), -1);
  return strcmp (first, second);
}

GPtrArray *
mesh_mod_folder_load (const gchar *path, gboolean parse_details, GCancellable *cancellable, GError **error)
{
  g_autoptr (GFile) directory = g_file_new_for_path (path);
  g_autoptr (GFileEnumerator) entries = g_file_enumerate_children (directory, "standard::name,standard::is-hidden",
                                                                   G_FILE_QUERY_INFO_NOFOLLOW_SYMLINKS, cancellable, error);
  if (!entries)
    return NULL;
  g_autoptr (GPtrArray) mods = g_ptr_array_new_with_free_func (g_object_unref);
  for (;;)
    {
      g_autoptr (GError) read_error = NULL;
      g_autoptr (GFileInfo) info = g_file_enumerator_next_file (entries, cancellable, &read_error);
      if (!info)
        {
          if (read_error)
            {
              g_propagate_error (error, g_steal_pointer (&read_error));
              return NULL;
            }
          break;
        }
      const gchar *name = g_file_info_get_name (info);
      if (*name == '.' || g_file_info_get_is_hidden (info))
        continue;
      g_autofree gchar *file = g_build_filename (path, name, NULL);
      MeshMod *mod = mesh_mod_open (file, NULL);
      if (!mod)
        continue;
      if (parse_details)
        mesh_mod_set_details (mod, mesh_mod_parse_local (mesh_mod_path (mod), mesh_mod_kind (mod)));
      g_ptr_array_add (mods, mod);
    }
  g_ptr_array_sort (mods, compare_names);
  return g_steal_pointer (&mods);
}
