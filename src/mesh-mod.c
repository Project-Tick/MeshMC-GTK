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

#include "mesh-mod.h"

#include "mesh-file-system.h"

struct _MeshMod
{
  GObject parent_instance;
  gchar *path;
  gchar *id;
  gchar *name;
  MeshModKind kind;
  gboolean enabled;
  gint64 modified;
  MeshModDetails *details;
};

G_DEFINE_FINAL_TYPE (MeshMod, mesh_mod, G_TYPE_OBJECT)

void
mesh_mod_details_free (MeshModDetails *details)
{
  g_free (details->id);
  g_free (details->name);
  g_free (details->version);
  g_free (details->minecraft_version);
  g_free (details->homepage);
  g_free (details->update_url);
  g_free (details->description);
  g_strfreev (details->authors);
  g_free (details->credits);
  g_free (details);
}

static void
finalize (GObject *object)
{
  MeshMod *mod = MESH_MOD (object);
  g_free (mod->path);
  g_free (mod->id);
  g_free (mod->name);
  g_clear_pointer (&mod->details, mesh_mod_details_free);
  G_OBJECT_CLASS (mesh_mod_parent_class)->finalize (object);
}

static void
mesh_mod_class_init (MeshModClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = finalize;
}

static void
mesh_mod_init (MeshMod *mod)
{
  (void) mod;
}

MeshMod *
mesh_mod_open (const gchar *path, GError **error)
{
  g_autoptr (GFile) file = g_file_new_for_path (path);
  g_autoptr (GFileInfo) info = g_file_query_info (file, "standard::type,time::modified", G_FILE_QUERY_INFO_NONE, NULL, error);
  if (!info)
    return NULL;
  GFileType type = g_file_info_get_file_type (info);
  if (type != G_FILE_TYPE_REGULAR && type != G_FILE_TYPE_DIRECTORY)
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_FILENAME, "Expected a mod file or folder");
      return NULL;
    }
  MeshMod *mod = g_object_new (MESH_TYPE_MOD, NULL);
  mod->path = g_file_get_path (file);
  mod->id = g_file_get_basename (file);
  mod->modified = g_file_info_get_attribute_uint64 (info, G_FILE_ATTRIBUTE_TIME_MODIFIED);
  mod->enabled = type == G_FILE_TYPE_DIRECTORY || !g_str_has_suffix (mod->id, ".disabled");
  g_autofree gchar *basename = mod->enabled ? g_strdup (mod->id) : g_strndup (mod->id, strlen (mod->id) - 9);
  const gchar *suffix = strrchr (basename, '.');
  if (type == G_FILE_TYPE_DIRECTORY)
    mod->kind = MESH_MOD_DIRECTORY;
  else if (g_strcmp0 (suffix, ".zip") == 0 || g_strcmp0 (suffix, ".jar") == 0)
    mod->kind = MESH_MOD_ZIP;
  else if (g_strcmp0 (suffix, ".litemod") == 0)
    mod->kind = MESH_MOD_LITEMOD;
  else
    mod->kind = MESH_MOD_FILE;
  mod->name = (mod->kind == MESH_MOD_ZIP || mod->kind == MESH_MOD_LITEMOD) ? g_strndup (basename, suffix - basename) : g_strdup (basename);
  return mod;
}

const gchar *
mesh_mod_path (MeshMod *mod)
{
  return mod->path;
}

const gchar *
mesh_mod_id (MeshMod *mod)
{
  return mod->id;
}

const gchar *
mesh_mod_name (MeshMod *mod)
{
  return mod->details && mod->details->name && *mod->details->name ? mod->details->name : mod->name;
}

MeshModKind
mesh_mod_kind (MeshMod *mod)
{
  return mod->kind;
}

gboolean
mesh_mod_enabled (MeshMod *mod)
{
  return mod->enabled;
}

gint64
mesh_mod_modified (MeshMod *mod)
{
  return mod->modified;
}

const MeshModDetails *
mesh_mod_details (MeshMod *mod)
{
  return mod->details;
}

void
mesh_mod_set_details (MeshMod *mod, MeshModDetails *details)
{
  g_clear_pointer (&mod->details, mesh_mod_details_free);
  mod->details = details;
}

gboolean
mesh_mod_set_enabled (MeshMod *mod, gboolean enabled, GError **error)
{
  if (mod->enabled == enabled)
    return TRUE;
  if (mod->kind == MESH_MOD_DIRECTORY)
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_NOT_SUPPORTED, "Mod folders cannot be disabled");
      return FALSE;
    }
  g_autofree gchar *path = enabled ? g_strndup (mod->path, strlen (mod->path) - 9) : g_strconcat (mod->path, ".disabled", NULL);
  g_autoptr (GFile) from = g_file_new_for_path (mod->path);
  g_autoptr (GFile) to = g_file_new_for_path (path);
  if (!g_file_move (from, to, G_FILE_COPY_NO_FALLBACK_FOR_MOVE, NULL, NULL, NULL, error))
    return FALSE;
  g_free (mod->id);
  mod->id = g_path_get_basename (path);
  g_free (mod->path);
  mod->path = g_steal_pointer (&path);
  mod->enabled = enabled;
  return TRUE;
}

gboolean
mesh_mod_delete (MeshMod *mod, GError **error)
{
  return mesh_fs_remove (mod->path, error);
}
