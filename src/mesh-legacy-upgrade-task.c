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

#include "mesh-legacy-upgrade-task.h"

#include "mesh-json-format.h"
#include "mesh-legacy-mod-list.h"
#include "mesh-mod.h"
#include "mesh-pack-profile.h"
#include "mesh-zip.h"

struct _MeshLegacyUpgradeTask
{
  MeshInstanceTask parent_instance;
  gchar *source;
  gchar *game_name;
  gchar *main_jar;
  gchar *version;
};

G_DEFINE_FINAL_TYPE (MeshLegacyUpgradeTask, mesh_legacy_upgrade_task, MESH_TYPE_INSTANCE_TASK)

static gchar *
version_from_class (const gchar *jar)
{
  g_autoptr (GBytes) bytes = jar ? mesh_zip_read_file (jar, "net/minecraft/client/Minecraft.class", 8 * 1024 * 1024, NULL, NULL) : NULL;
  if (!bytes)
    return NULL;
  gsize size;
  const guint8 *data = g_bytes_get_data (bytes, &size);
  if (size < 10 || memcmp (data, "\xca\xfe\xba\xbe", 4) != 0)
    return NULL;
  guint constants = ((guint) data[8] << 8) | data[9];
  gsize offset = 10;
  for (guint i = 1; i < constants && offset < size; ++i)
    {
      const guint8 tag = data[offset++];
      guint width;
      switch (tag)
        {
        case 1:
          if (size - offset < 2)
            return NULL;
          width = ((guint) data[offset] << 8) | data[offset + 1];
          offset += 2;
          if (width > size - offset)
            return NULL;
          if (width > 20 && memcmp (data + offset, "Minecraft Minecraft ", 20) == 0)
            {
              g_autofree gchar *version = g_strndup ((const gchar *) data + offset + 20, width - 20);
              if (mesh_meta_valid_segment (version))
                return g_steal_pointer (&version);
            }
          break;
        case 3:
        case 4:
        case 9:
        case 10:
        case 11:
        case 12:
        case 17:
        case 18:
          width = 4;
          break;
        case 5:
        case 6:
          width = 8;
          ++i;
          break;
        case 7:
        case 8:
        case 16:
        case 19:
        case 20:
          width = 2;
          break;
        case 15:
          width = 3;
          break;
        default:
          return NULL;
        }
      if (width > size - offset)
        return NULL;
      offset += width;
    }
  return NULL;
}

static gboolean
execute (MeshInstanceTask *task, GCancellable *cancellable, GError **error)
{
  const MeshLegacyUpgradeTask *self = MESH_LEGACY_UPGRADE_TASK (task);
  const MeshInstanceTaskOptions *options = mesh_instance_task_options (task);
  if (!self->version)
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "Cannot determine the legacy Minecraft version");
      return FALSE;
    }
  if (g_cancellable_set_error_if_cancelled (cancellable, error) ||
      !mesh_fs_copy (self->source, options->staging_path, TRUE, NULL, NULL, error))
    return FALSE;
  g_autoptr (MeshPackProfile) profile = mesh_pack_profile_new (options->staging_path, NULL, NULL);
  if (!mesh_pack_profile_set_version (profile, "net.minecraft", self->version, TRUE, error))
    return FALSE;
  g_autofree gchar *local = g_build_filename (options->staging_path, "libraries", NULL);
  if (self->main_jar && !mesh_pack_profile_install_jar (profile, self->main_jar, local, TRUE, error))
    return FALSE;

  g_autofree gchar *legacy_mods = g_build_filename (options->staging_path, "instMods", NULL);
  g_autofree gchar *order = g_build_filename (options->staging_path, "modlist", NULL);
  g_autofree gchar *jar_mods = g_build_filename (options->staging_path, "jarmods", NULL);
  g_autoptr (GPtrArray) mods = mesh_legacy_mod_list_read (legacy_mods, order, error);
  if (!mods)
    return FALSE;
  for (guint i = 0; i < mods->len; ++i)
    {
      MeshMod *mod = mods->pdata[i];
      if (g_cancellable_set_error_if_cancelled (cancellable, error))
        return FALSE;
      if (mesh_mod_enabled (mod) && mesh_mod_kind (mod) != MESH_MOD_DIRECTORY &&
          !mesh_pack_profile_install_jar (profile, mesh_mod_path (mod), jar_mods, FALSE, error))
        return FALSE;
    }

  g_autofree gchar *game = g_build_filename (options->staging_path, self->game_name, NULL);
  const gchar *const obsolete[] = { "modlist", "version", "instMods", "bin", "MultiMCLauncher.jar", "icon.png" };
  for (guint i = 0; i < G_N_ELEMENTS (obsolete); ++i)
    {
      g_autofree gchar *path = g_build_filename (i < 3 ? options->staging_path : game, obsolete[i], NULL);
      if (!mesh_fs_remove (path, error))
        return FALSE;
    }
  return mesh_instance_task_write_config (task, "OneSix", MESH_INSTANCE_CONFIG_NONE, error);
}

static void
finalize (GObject *object)
{
  MeshLegacyUpgradeTask *task = MESH_LEGACY_UPGRADE_TASK (object);
  g_free (task->source);
  g_free (task->game_name);
  g_free (task->main_jar);
  g_free (task->version);
  G_OBJECT_CLASS (mesh_legacy_upgrade_task_parent_class)->finalize (object);
}

static void
mesh_legacy_upgrade_task_class_init (MeshLegacyUpgradeTaskClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = finalize;
  MESH_INSTANCE_TASK_CLASS (klass)->execute = execute;
}

static void
mesh_legacy_upgrade_task_init (MeshLegacyUpgradeTask *task)
{
  (void) task;
}

MeshInstanceTask *
mesh_legacy_upgrade_task_new (MeshLegacyInstance *instance)
{
  MeshLegacyUpgradeTask *task = g_object_new (MESH_TYPE_LEGACY_UPGRADE_TASK, NULL);
  MeshInstance *base = MESH_INSTANCE (instance);
  task->source = g_strdup (mesh_instance_root (base));
  task->game_name = g_path_get_basename (mesh_instance_path (base, MESH_INSTANCE_GAME_ROOT));
  task->main_jar = mesh_legacy_instance_main_jar (instance);
  task->version = mesh_instance_setting_string (base, "IntendedJarVersion", "");
  if (!*task->version)
    {
      g_free (task->version);
      task->version = mesh_instance_setting_string (base, "JarVersion", "");
    }
  if (!mesh_meta_valid_segment (task->version))
    {
      g_clear_pointer (&task->version, g_free);
      g_autofree gchar *base_jar = mesh_legacy_instance_base_jar (instance);
      task->version = version_from_class (base_jar);
      if (!task->version)
        {
          g_autofree gchar *patched_jar = mesh_legacy_instance_runnable_jar (instance);
          task->version = version_from_class (patched_jar);
        }
    }
  return MESH_INSTANCE_TASK (task);
}
