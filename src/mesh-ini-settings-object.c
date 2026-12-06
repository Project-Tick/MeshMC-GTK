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

#include "mesh-ini-settings-object.h"
#include "mesh-ini-file.h"

static GHashTable *
read_or_new (const gchar *path, GError **error)
{
  g_autoptr (GError) failure = NULL;
  GHashTable *values = mesh_ini_read (path, &failure);
  if (values)
    return values;
  if (g_error_matches (failure, G_FILE_ERROR, G_FILE_ERROR_NOENT))
    return mesh_ini_new ();
  g_propagate_error (error, g_steal_pointer (&failure));
  return NULL;
}

MeshSettings *
mesh_ini_settings_new (const gchar *path, GError **error)
{
  g_autoptr (GHashTable) values = read_or_new (path, error);
  if (!values)
    return NULL;
  MeshSettings *store = mesh_settings_new ();
  mesh_settings_attach_ini (store, path, values);
  return store;
}

gboolean
mesh_ini_settings_set_path (MeshSettings *store, const gchar *path, GError **error)
{
  if (!mesh_settings_save (store, error))
    return FALSE;
  g_autoptr (GHashTable) values = read_or_new (path, error);
  if (!values)
    return FALSE;
  mesh_settings_attach_ini (store, path, values);
  return TRUE;
}

static GVariant *
instance_get (gpointer data, const gchar *key)
{
  return mesh_settings_get (data, key);
}

static GVariant *
instance_default (gpointer data, const gchar *key)
{
  return mesh_settings_default (data, key);
}

static gboolean
instance_set (gpointer data, const gchar *key, GVariant *value, GError **error)
{
  return mesh_settings_set (data, key, value, error);
}

static gboolean
instance_reload (gpointer data, GError **error)
{
  return mesh_settings_reload (data, error);
}

MeshInstanceSettings
mesh_settings_instance_backend (MeshSettings *store)
{
  return (MeshInstanceSettings){
    .data = g_object_ref (store),
    .destroy = g_object_unref,
    .get = instance_get,
    .get_default = instance_default,
    .set = instance_set,
    .reload = instance_reload,
  };
}
