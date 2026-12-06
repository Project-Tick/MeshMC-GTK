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

#pragma once

#include <gio/gio.h>

G_BEGIN_DECLS

typedef struct _MeshSettings MeshSettings;

#define MESH_TYPE_SETTING (mesh_setting_get_type ())
G_DECLARE_FINAL_TYPE (MeshSetting, mesh_setting, MESH, SETTING, GObject)

/* Signals: changed (GVariant), reset (). */
const gchar *mesh_setting_id (MeshSetting *setting);
const gchar *const *mesh_setting_keys (MeshSetting *setting);
GVariant *mesh_setting_get (MeshSetting *setting);
GVariant *mesh_setting_default (MeshSetting *setting);
gboolean mesh_setting_set (MeshSetting *setting, GVariant *value, GError **error);
gboolean mesh_setting_reset (MeshSetting *setting, GError **error);
gboolean mesh_setting_value_as_boolean (GVariant *value);

typedef enum
{
  MESH_SETTING_LOCAL,
  MESH_SETTING_OVERRIDE,
  MESH_SETTING_PASSTHROUGH
} MeshSettingKind;

/* Used by the settings store to construct and publish registered settings. */
MeshSetting *mesh_setting_new (MeshSettings *store, const gchar *const *keys, GVariant *default_value, MeshSettingKind kind, MeshSetting *origin, MeshSetting *gate);
void mesh_setting_add_override_gate (MeshSetting *setting, MeshSetting *gate);
void mesh_setting_publish (MeshSetting *setting, GVariant *value, gboolean reset);

G_END_DECLS
