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

#include "mesh-setting.h"

G_BEGIN_DECLS

#define MESH_TYPE_SETTINGS (mesh_settings_get_type ())
G_DECLARE_FINAL_TYPE (MeshSettings, mesh_settings, MESH, SETTINGS, GObject)

/* Signals: setting-changed (MeshSetting, GVariant), setting-reset (MeshSetting). */
MeshSettings *mesh_settings_new (void);
MeshSetting *mesh_settings_register (MeshSettings *store, const gchar *const *keys, GVariant *default_value);
MeshSetting *mesh_settings_register_key (MeshSettings *store, const gchar *key, GVariant *default_value);
MeshSetting *mesh_settings_register_link (MeshSettings *store, MeshSetting *origin, MeshSetting *gate, MeshSettingKind kind);
MeshSetting *mesh_settings_lookup (MeshSettings *store, const gchar *id);
gboolean mesh_settings_contains (MeshSettings *store, const gchar *id);
GVariant *mesh_settings_get (MeshSettings *store, const gchar *id);
GVariant *mesh_settings_default (MeshSettings *store, const gchar *id);
gboolean mesh_settings_set (MeshSettings *store, const gchar *id, GVariant *value, GError **error);
gboolean mesh_settings_reset (MeshSettings *store, const gchar *id, GError **error);

void mesh_settings_suspend (MeshSettings *store);
gboolean mesh_settings_resume (MeshSettings *store, GError **error);
gboolean mesh_settings_save (MeshSettings *store, GError **error);
gboolean mesh_settings_reload (MeshSettings *store, GError **error);

/* Storage hooks used by MeshSetting and the INI-backed constructor. */
GVariant *mesh_settings_read_local (MeshSettings *store, const gchar *const *keys);
gboolean mesh_settings_write_linked (GPtrArray *stores, const gchar *const *keys, GVariant *value, GError **error);
void mesh_settings_attach_ini (MeshSettings *store, const gchar *path, GHashTable *values);
const gchar *mesh_settings_ini_path (MeshSettings *store);

G_END_DECLS
