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

#include "mesh-setting.h"
#include "mesh-settings-object.h"

struct _MeshSetting
{
  GObject parent;
  gchar **keys;
  GVariant *default_value;
  MeshSettingKind kind;
  MeshSetting *origin;
  MeshSetting *gate;
  MeshSetting *additional_gate;
  GWeakRef store;
};

G_DEFINE_TYPE (MeshSetting, mesh_setting, G_TYPE_OBJECT)

enum
{
  CHANGED,
  RESET,
  SIGNAL_COUNT
};
static guint signals[SIGNAL_COUNT];

static void
setting_finalize (GObject *object)
{
  MeshSetting *setting = MESH_SETTING (object);
  g_strfreev (setting->keys);
  g_clear_pointer (&setting->default_value, g_variant_unref);
  g_clear_object (&setting->origin);
  g_clear_object (&setting->gate);
  g_clear_object (&setting->additional_gate);
  g_weak_ref_clear (&setting->store);
  G_OBJECT_CLASS (mesh_setting_parent_class)->finalize (object);
}

static void
mesh_setting_class_init (MeshSettingClass *klass)
{
  GObjectClass *object = G_OBJECT_CLASS (klass);
  object->finalize = setting_finalize;
  signals[CHANGED] = g_signal_new ("changed", G_TYPE_FROM_CLASS (klass), G_SIGNAL_RUN_LAST, 0,
                                   NULL, NULL, NULL, G_TYPE_NONE, 1, G_TYPE_VARIANT);
  signals[RESET] = g_signal_new ("reset", G_TYPE_FROM_CLASS (klass), G_SIGNAL_RUN_LAST, 0,
                                 NULL, NULL, NULL, G_TYPE_NONE, 0);
}

static void
mesh_setting_init (MeshSetting *setting)
{
  g_weak_ref_init (&setting->store, NULL);
}

MeshSetting *
mesh_setting_new (MeshSettings *store, const gchar *const *keys, GVariant *default_value, MeshSettingKind kind, MeshSetting *origin, MeshSetting *gate)
{
  MeshSetting *setting = g_object_new (MESH_TYPE_SETTING, NULL);
  setting->keys = g_strdupv ((gchar **) keys);
  setting->default_value = default_value ? g_variant_ref_sink (default_value) : NULL;
  setting->kind = kind;
  setting->origin = origin ? g_object_ref (origin) : NULL;
  setting->gate = gate ? g_object_ref (gate) : NULL;
  g_weak_ref_set (&setting->store, store);
  return setting;
}

const gchar *
mesh_setting_id (MeshSetting *setting)
{
  return setting->keys[0];
}

const gchar *const *
mesh_setting_keys (MeshSetting *setting)
{
  return (const gchar *const *) setting->keys;
}

gboolean
mesh_setting_value_as_boolean (GVariant *value)
{
  if (!value)
    return FALSE;
  switch (g_variant_classify (value))
    {
    case G_VARIANT_CLASS_BOOLEAN:
      return g_variant_get_boolean (value);
    case G_VARIANT_CLASS_STRING:
      {
        const gchar *text = g_variant_get_string (value, NULL);
        return *text && !g_str_equal (text, "0") && g_ascii_strcasecmp (text, "false") != 0;
      }
    case G_VARIANT_CLASS_BYTE:
      return g_variant_get_byte (value) != 0;
    case G_VARIANT_CLASS_INT16:
      return g_variant_get_int16 (value) != 0;
    case G_VARIANT_CLASS_UINT16:
      return g_variant_get_uint16 (value) != 0;
    case G_VARIANT_CLASS_INT32:
      return g_variant_get_int32 (value) != 0;
    case G_VARIANT_CLASS_UINT32:
      return g_variant_get_uint32 (value) != 0;
    case G_VARIANT_CLASS_INT64:
      return g_variant_get_int64 (value) != 0;
    case G_VARIANT_CLASS_UINT64:
      return g_variant_get_uint64 (value) != 0;
    case G_VARIANT_CLASS_DOUBLE:
      return g_variant_get_double (value) != 0;
    default:
      return FALSE;
    }
}

void
mesh_setting_add_override_gate (MeshSetting *setting, MeshSetting *gate)
{
  g_set_object (&setting->additional_gate, gate);
}

static gboolean
overriding (MeshSetting *setting)
{
  g_autoptr (GVariant) value = setting->gate ? mesh_setting_get (setting->gate) : NULL;
  if (mesh_setting_value_as_boolean (value))
    return TRUE;
  g_autoptr (GVariant) additional = setting->additional_gate ? mesh_setting_get (setting->additional_gate) : NULL;
  return mesh_setting_value_as_boolean (additional);
}

GVariant *
mesh_setting_default (MeshSetting *setting)
{
  if (setting->kind == MESH_SETTING_LOCAL)
    return setting->default_value ? g_variant_ref (setting->default_value) : NULL;
  if (setting->kind == MESH_SETTING_OVERRIDE || overriding (setting))
    return mesh_setting_get (setting->origin);
  return mesh_setting_default (setting->origin);
}

GVariant *
mesh_setting_get (MeshSetting *setting)
{
  if (setting->kind != MESH_SETTING_LOCAL && !overriding (setting))
    return mesh_setting_get (setting->origin);
  g_autoptr (MeshSettings) store = g_weak_ref_get (&setting->store);
  g_autoptr (GVariant) value = store ? mesh_settings_read_local (store, mesh_setting_keys (setting)) : NULL;
  if (!value)
    return mesh_setting_default (setting);

  MeshSetting *schema = setting;
  while (schema->origin)
    schema = schema->origin;
  GVariant *expected = schema->default_value;
  if (!expected || !g_variant_is_of_type (value, G_VARIANT_TYPE_STRING) ||
      g_variant_is_of_type (expected, G_VARIANT_TYPE_STRING))
    return g_steal_pointer (&value);

  // The INI format carries plain text. Decode known keys using their
  // registered type, without rewriting values or unrelated keys on load.
  const gchar *text = g_variant_get_string (value, NULL);
  if (g_variant_is_of_type (expected, G_VARIANT_TYPE_BOOLEAN))
    return g_variant_ref_sink (g_variant_new_boolean (mesh_setting_value_as_boolean (value)));
  if (g_variant_is_of_type (expected, G_VARIANT_TYPE_INT32))
    {
      gint64 integer;
      if (g_ascii_string_to_signed (text, 10, G_MININT32, G_MAXINT32, &integer, NULL))
        return g_variant_ref_sink (g_variant_new_int32 ((gint32) integer));
      return mesh_setting_default (setting);
    }
  if (g_variant_is_of_type (expected, G_VARIANT_TYPE_INT64))
    {
      gint64 integer;
      if (g_ascii_string_to_signed (text, 10, G_MININT64, G_MAXINT64, &integer, NULL))
        return g_variant_ref_sink (g_variant_new_int64 (integer));
      return mesh_setting_default (setting);
    }
  return g_steal_pointer (&value);
}

void
mesh_setting_publish (MeshSetting *setting, GVariant *value, gboolean reset)
{
  if (reset)
    g_signal_emit (setting, signals[RESET], 0);
  else
    g_signal_emit (setting, signals[CHANGED], 0, value);
}

gboolean
mesh_setting_set (MeshSetting *setting, GVariant *value, GError **error)
{
  g_autoptr (GVariant) owned = value ? g_variant_ref_sink (value) : NULL;
  g_autoptr (GPtrArray) stores = g_ptr_array_new_with_free_func (g_object_unref);
  MeshSetting *current = setting;
  for (;;)
    {
      if (current->kind != MESH_SETTING_PASSTHROUGH || overriding (current))
        {
          MeshSettings *store = g_weak_ref_get (&current->store);
          if (!store)
            {
              g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_CLOSED, "Setting store is closed");
              return FALSE;
            }
          g_ptr_array_add (stores, store);
        }
      if (current->kind != MESH_SETTING_PASSTHROUGH)
        break;
      current = current->origin;
    }
  return mesh_settings_write_linked (stores, mesh_setting_keys (setting), owned, error);
}

gboolean
mesh_setting_reset (MeshSetting *setting, GError **error)
{
  return mesh_setting_set (setting, NULL, error);
}
