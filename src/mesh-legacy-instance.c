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

#include "mesh-legacy-instance.h"

#include "mesh-ini-settings-object.h"
#include "mesh-json-format.h"

struct _MeshLegacyInstance
{
  MeshInstance parent_instance;
  gchar *data_root;
  gchar *game;
  gchar *mods;
  gchar *config;
  MeshWorldList *worlds;
};

G_DEFINE_FINAL_TYPE (MeshLegacyInstance, mesh_legacy_instance, MESH_TYPE_INSTANCE)

static void
finalize (GObject *object)
{
  MeshLegacyInstance *self = MESH_LEGACY_INSTANCE (object);
  g_free (self->data_root);
  g_free (self->game);
  g_free (self->mods);
  g_free (self->config);
  g_clear_object (&self->worlds);
  G_OBJECT_CLASS (mesh_legacy_instance_parent_class)->finalize (object);
}

static gboolean
can_edit (MeshInstance *instance)
{
  (void) instance;
  return TRUE;
}

static gboolean
cannot_launch_or_export (MeshInstance *instance)
{
  (void) instance;
  return FALSE;
}

static const gchar *
description (MeshInstance *instance)
{
  (void) instance;
  return "Instance from a previous launcher version";
}

static gchar **
traits (MeshInstance *instance)
{
  (void) instance;
  return g_strdupv ((GStrv) (const gchar *const[]){ "legacy-instance", "texturepacks", NULL });
}

static const gchar *
path (MeshInstance *instance, MeshInstancePath type)
{
  MeshLegacyInstance *self = MESH_LEGACY_INSTANCE (instance);
  if (type == MESH_INSTANCE_MODS_ROOT)
    return self->mods;
  if (type == MESH_INSTANCE_CONFIG_ROOT)
    return self->config;
  return self->game;
}

static void
mesh_legacy_instance_class_init (MeshLegacyInstanceClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = finalize;
  MeshInstanceClass *base = MESH_INSTANCE_CLASS (klass);
  base->can_launch = cannot_launch_or_export;
  base->can_export = cannot_launch_or_export;
  base->can_edit = can_edit;
  base->path = path;
  base->description = description;
  base->traits = traits;
}

static void
mesh_legacy_instance_init (MeshLegacyInstance *self)
{
  (void) self;
}

MeshInstance *
mesh_legacy_instance_new (const gchar *root, const gchar *data_root, MeshSettings *settings)
{
  MeshLegacyInstance *instance = g_object_new (MESH_TYPE_LEGACY_INSTANCE, NULL);
  instance->data_root = g_strdup (data_root);
  g_autofree gchar *old = g_build_filename (root, "minecraft", NULL);
  g_autofree gchar *normal = g_build_filename (root, ".minecraft", NULL);
  instance->game = g_strdup (g_file_test (old, G_FILE_TEST_IS_DIR) && !g_file_test (normal, G_FILE_TEST_EXISTS) ? old : normal);
  instance->mods = g_build_filename (instance->game, "mods", NULL);
  instance->config = g_build_filename (instance->game, "config", NULL);
  mesh_settings_register_key (settings, "name", g_variant_new_string ("Unnamed Instance"));
  mesh_settings_register_key (settings, "iconKey", g_variant_new_string ("default"));
  mesh_settings_register_key (settings, "notes", g_variant_new_string (""));
  mesh_settings_register_key (settings, "NeedsRebuild", g_variant_new_boolean (TRUE));
  mesh_settings_register_key (settings, "ShouldUpdate", g_variant_new_boolean (FALSE));
  mesh_settings_register_key (settings, "UseCustomBaseJar", g_variant_new_boolean (TRUE));
  mesh_settings_register_key (settings, "CustomBaseJar", g_variant_new_string (""));
  mesh_settings_register_key (settings, "JarVersion", g_variant_new_string (""));
  mesh_settings_register_key (settings, "IntendedJarVersion", g_variant_new_string (""));
  MeshInstanceSettings backend = mesh_settings_instance_backend (settings);
  mesh_instance_initialize (MESH_INSTANCE (instance), root, &backend);
  return MESH_INSTANCE (instance);
}

MeshWorldList *
mesh_legacy_instance_worlds (MeshLegacyInstance *instance, GError **error)
{
  if (!instance->worlds)
    {
      g_autofree gchar *path = g_build_filename (instance->game, "saves", NULL);
      instance->worlds = mesh_world_list_new (path, error);
    }
  return instance->worlds;
}

gchar *
mesh_legacy_instance_runnable_jar (MeshLegacyInstance *instance)
{
  return g_build_filename (instance->game, "bin", "minecraft.jar", NULL);
}

gchar *
mesh_legacy_instance_base_jar (MeshLegacyInstance *instance)
{
  MeshInstance *base = MESH_INSTANCE (instance);
  if (mesh_instance_setting_boolean (base, "UseCustomBaseJar"))
    {
      g_autofree gchar *custom = mesh_instance_setting_string (base, "CustomBaseJar", "");
      if (*custom)
        return g_canonicalize_filename (custom, mesh_instance_root (base));
      return g_build_filename (instance->game, "bin", "mcbackup.jar", NULL);
    }
  g_autofree gchar *version = mesh_instance_setting_string (base, "IntendedJarVersion", "");
  if (!mesh_meta_valid_segment (version))
    return NULL;
  g_autofree gchar *name = g_strconcat (version, ".jar", NULL);
  return g_build_filename (instance->data_root, "versions", version, name, NULL);
}

gchar *
mesh_legacy_instance_main_jar (MeshLegacyInstance *instance)
{
  if (mesh_instance_setting_boolean (MESH_INSTANCE (instance), "UseCustomBaseJar"))
    {
      g_autofree gchar *base = mesh_legacy_instance_base_jar (instance);
      if (base && g_file_test (base, G_FILE_TEST_IS_REGULAR))
        return g_steal_pointer (&base);
    }
  g_autofree gchar *path = mesh_legacy_instance_runnable_jar (instance);
  return g_file_test (path, G_FILE_TEST_IS_REGULAR) ? g_steal_pointer (&path) : NULL;
}
