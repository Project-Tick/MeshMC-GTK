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

#include "mesh-settings-object.h"
#include "mesh-ini-file.h"

struct _MeshSettings
{
  GObject parent;
  GHashTable *settings;
  GHashTable *values;
  gchar *path;
  guint suspended;
  gboolean dirty;
};

G_DEFINE_TYPE (MeshSettings, mesh_settings, G_TYPE_OBJECT)

enum
{
  SETTING_CHANGED,
  SETTING_RESET,
  SIGNAL_COUNT
};
static guint signals[SIGNAL_COUNT];

static void
settings_finalize (GObject *object)
{
  MeshSettings *store = MESH_SETTINGS (object);
  g_hash_table_unref (store->settings);
  g_hash_table_unref (store->values);
  g_free (store->path);
  G_OBJECT_CLASS (mesh_settings_parent_class)->finalize (object);
}

static void
mesh_settings_class_init (MeshSettingsClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = settings_finalize;
  const GType type = G_TYPE_FROM_CLASS (klass);
  signals[SETTING_CHANGED] = g_signal_new ("setting-changed", type, G_SIGNAL_RUN_LAST, 0, NULL, NULL, NULL,
                                           G_TYPE_NONE, 2, MESH_TYPE_SETTING, G_TYPE_VARIANT);
  signals[SETTING_RESET] = g_signal_new ("setting-reset", type, G_SIGNAL_RUN_LAST, 0, NULL, NULL, NULL,
                                         G_TYPE_NONE, 1, MESH_TYPE_SETTING);
}

static void
mesh_settings_init (MeshSettings *store)
{
  store->settings = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, g_object_unref);
  store->values = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, (GDestroyNotify) g_variant_unref);
}

MeshSettings *
mesh_settings_new (void)
{
  return g_object_new (MESH_TYPE_SETTINGS, NULL);
}

static MeshSetting *
register_setting (MeshSettings *store, const gchar *const *keys, GVariant *value, MeshSettingKind kind, MeshSetting *origin, MeshSetting *gate)
{
  if (!keys || !keys[0] || !*keys[0] || mesh_settings_contains (store, keys[0]))
    return NULL;
  MeshSetting *setting = mesh_setting_new (store, keys, value, kind, origin, gate);
  g_hash_table_insert (store->settings, g_strdup (keys[0]), setting);
  return setting;
}

MeshSetting *
mesh_settings_register (MeshSettings *store, const gchar *const *keys, GVariant *default_value)
{
  g_autoptr (GVariant) value = default_value ? g_variant_ref_sink (default_value) : NULL;
  return register_setting (store, keys, value, MESH_SETTING_LOCAL, NULL, NULL);
}

MeshSetting *
mesh_settings_register_key (MeshSettings *store, const gchar *key, GVariant *default_value)
{
  const gchar *keys[] = { key, NULL };
  return mesh_settings_register (store, keys, default_value);
}

MeshSetting *
mesh_settings_register_link (MeshSettings *store, MeshSetting *origin, MeshSetting *gate, MeshSettingKind kind)
{
  g_return_val_if_fail (MESH_IS_SETTING (origin), NULL);
  return register_setting (store, mesh_setting_keys (origin), NULL, kind, origin, gate);
}

MeshSetting *
mesh_settings_lookup (MeshSettings *store, const gchar *id)
{
  return g_hash_table_lookup (store->settings, id);
}

gboolean
mesh_settings_contains (MeshSettings *store, const gchar *id)
{
  return g_hash_table_contains (store->settings, id);
}

GVariant *
mesh_settings_get (MeshSettings *store, const gchar *id)
{
  MeshSetting *setting = mesh_settings_lookup (store, id);
  return setting ? mesh_setting_get (setting) : NULL;
}

GVariant *
mesh_settings_default (MeshSettings *store, const gchar *id)
{
  MeshSetting *setting = mesh_settings_lookup (store, id);
  return setting ? mesh_setting_default (setting) : NULL;
}

gboolean
mesh_settings_set (MeshSettings *store, const gchar *id, GVariant *value, GError **error)
{
  g_autoptr (GVariant) owned = value ? g_variant_ref_sink (value) : NULL;
  MeshSetting *setting = mesh_settings_lookup (store, id);
  if (setting)
    return mesh_setting_set (setting, owned, error);
  g_set_error (error, G_IO_ERROR, G_IO_ERROR_NOT_FOUND, "Unknown setting: %s", id);
  return FALSE;
}

gboolean
mesh_settings_reset (MeshSettings *store, const gchar *id, GError **error)
{
  return mesh_settings_set (store, id, NULL, error);
}

static gchar *
serialize_value (GVariant *value)
{
  if (g_variant_is_of_type (value, G_VARIANT_TYPE_STRING))
    return g_variant_dup_string (value, NULL);
  if (g_variant_is_of_type (value, G_VARIANT_TYPE_BOOLEAN))
    return g_strdup (g_variant_get_boolean (value) ? "true" : "false");
  return g_variant_print (value, FALSE);
}

gboolean
mesh_settings_save (MeshSettings *store, GError **error)
{
  if (!store->path || !store->dirty)
    return TRUE;
  g_autoptr (GHashTable) strings = mesh_ini_new ();
  GHashTableIter iterator;
  gpointer key, value;
  g_hash_table_iter_init (&iterator, store->values);
  while (g_hash_table_iter_next (&iterator, &key, &value))
    g_hash_table_insert (strings, g_strdup (key), serialize_value (value));
  if (!mesh_ini_write (strings, store->path, error))
    return FALSE;
  store->dirty = FALSE;
  return TRUE;
}

static void
publish (MeshSettings *store, MeshSetting *setting, GVariant *value, gboolean reset)
{
  mesh_setting_publish (setting, value, reset);
  if (reset)
    g_signal_emit (store, signals[SETTING_RESET], 0, setting);
  else
    g_signal_emit (store, signals[SETTING_CHANGED], 0, setting, value);
}

GVariant *
mesh_settings_read_local (MeshSettings *store, const gchar *const *keys)
{
  for (const gchar *const *key = keys; *key; ++key)
    {
      GVariant *value = g_hash_table_lookup (store->values, *key);
      if (value)
        return g_variant_ref (value);
    }
  return NULL;
}

static void
unref_value (gpointer value)
{
  if (value)
    g_variant_unref (value);
}

typedef struct
{
  GPtrArray *values;
  gboolean dirty;
  gboolean saved;
} StoreBackup;

static void
free_backup (gpointer data)
{
  StoreBackup *backup = data;
  g_ptr_array_unref (backup->values);
  g_free (backup);
}

static StoreBackup *
apply_value (MeshSettings *store, const gchar *const *keys, GVariant *value)
{
  StoreBackup *backup = g_new0 (StoreBackup, 1);
  backup->values = g_ptr_array_new_with_free_func (unref_value);
  backup->dirty = store->dirty;
  for (const gchar *const *key = keys; *key; ++key)
    {
      GVariant *previous = g_hash_table_lookup (store->values, *key);
      g_ptr_array_add (backup->values, previous ? g_variant_ref (previous) : NULL);
      g_hash_table_remove (store->values, *key);
    }
  if (value)
    g_hash_table_insert (store->values, g_strdup (keys[0]), g_variant_ref (value));
  store->dirty = TRUE;
  return backup;
}

static void
restore_value (MeshSettings *store, const gchar *const *keys, const StoreBackup *backup)
{
  for (guint i = 0; keys[i]; ++i)
    {
      GVariant *previous = g_ptr_array_index (backup->values, i);
      if (previous)
        g_hash_table_replace (store->values, g_strdup (keys[i]), g_variant_ref (previous));
      else
        g_hash_table_remove (store->values, keys[i]);
    }
  store->dirty = backup->dirty;
  if (backup->saved)
    {
      g_autoptr (GError) error = NULL;
      store->dirty = TRUE;
      if (!mesh_settings_save (store, &error))
        g_warning ("Cannot restore settings in %s: %s", store->path, error->message);
      else
        store->dirty = backup->dirty;
    }
}

gboolean
mesh_settings_write_linked (GPtrArray *stores, const gchar *const *keys, GVariant *value, GError **error)
{
  g_autoptr (GPtrArray) backups = g_ptr_array_new_with_free_func (free_backup);
  for (guint i = 0; i < stores->len; ++i)
    g_ptr_array_add (backups, apply_value (stores->pdata[i], keys, value));
  for (guint i = 0; i < stores->len; ++i)
    {
      MeshSettings *store = stores->pdata[i];
      StoreBackup *backup = backups->pdata[i];
      if (!store->suspended && store->path)
        {
          if (!mesh_settings_save (store, error))
            {
              for (guint j = 0; j < stores->len; ++j)
                restore_value (stores->pdata[j], keys, backups->pdata[j]);
              return FALSE;
            }
          backup->saved = TRUE;
        }
    }

  for (guint i = 0; i < stores->len; ++i)
    {
      MeshSettings *store = stores->pdata[i];
      MeshSetting *setting = mesh_settings_lookup (store, keys[0]);
      if (setting)
        publish (store, setting, value, !value);
    }
  return TRUE;
}

void
mesh_settings_suspend (MeshSettings *store)
{
  ++store->suspended;
}

gboolean
mesh_settings_resume (MeshSettings *store, GError **error)
{
  if (store->suspended)
    --store->suspended;
  return store->suspended || mesh_settings_save (store, error);
}

void
mesh_settings_attach_ini (MeshSettings *store, const gchar *path, GHashTable *values)
{
  g_autofree gchar *new_path = g_strdup (path);
  g_free (store->path);
  store->path = g_steal_pointer (&new_path);
  g_hash_table_remove_all (store->values);

  GHashTableIter iterator;
  gpointer key, value;
  g_hash_table_iter_init (&iterator, values);
  while (g_hash_table_iter_next (&iterator, &key, &value))
    g_hash_table_insert (store->values, g_strdup (key), g_variant_ref_sink (g_variant_new_string (value)));
  store->dirty = FALSE;
}

const gchar *
mesh_settings_ini_path (MeshSettings *store)
{
  return store->path;
}

gboolean
mesh_settings_reload (MeshSettings *store, GError **error)
{
  if (store->path)
    {
      g_autoptr (GHashTable) values = mesh_ini_read (store->path, error);
      if (!values)
        return FALSE;
      mesh_settings_attach_ini (store, store->path, values);
    }
  g_autoptr (GList) settings = g_hash_table_get_values (store->settings);
  for (const GList *item = settings; item; item = item->next)
    g_object_ref (item->data);
  for (const GList *item = settings; item; item = item->next)
    {
      MeshSetting *setting = item->data;
      g_autoptr (GVariant) value = mesh_setting_get (setting);
      publish (store, setting, value, FALSE);
      g_object_unref (setting);
    }
  return TRUE;
}
