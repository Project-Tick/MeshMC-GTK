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

#include "mesh-base-instance.h"
#include "mesh-commandline.h"
#include "mesh-launch-task.h"
#include "mesh-null-instance.h"

#include "mesh-i18n.h"

typedef struct
{
  gchar *root;
  gchar *id;
  MeshInstanceSettings settings;
  MeshLaunchTask *launch_task;
  MeshLogModel *launch_log;
  MeshInstanceStatus status;
  gint64 started;
  gboolean counting;
  gboolean running;
  gboolean applying_pack_update;
  gboolean broken;
  gboolean update;
  gboolean crashed;
} MeshInstancePrivate;

G_DEFINE_ABSTRACT_TYPE_WITH_PRIVATE (MeshInstance, mesh_instance, G_TYPE_OBJECT)

enum
{
  PROPERTIES_CHANGED,
  LAUNCH_TASK_CHANGED,
  RUNNING_STATUS_CHANGED,
  STATUS_CHANGED,
  SIGNAL_COUNT
};

static guint signals[SIGNAL_COUNT];

static MeshInstancePrivate *
instance_data (MeshInstance *instance)
{
  return mesh_instance_get_instance_private (instance);
}

static void
dispose_instance (GObject *object)
{
  MeshInstancePrivate *data = instance_data (MESH_INSTANCE (object));
  g_clear_object (&data->launch_task);
  g_clear_object (&data->launch_log);
  G_OBJECT_CLASS (mesh_instance_parent_class)->dispose (object);
}

static void
finalize_instance (GObject *object)
{
  MeshInstancePrivate *data = instance_data (MESH_INSTANCE (object));
  if (data->settings.destroy)
    data->settings.destroy (data->settings.data);
  g_free (data->root);
  g_free (data->id);
  G_OBJECT_CLASS (mesh_instance_parent_class)->finalize (object);
}

static gboolean
can_launch_default (MeshInstance *instance)
{
  const MeshInstancePrivate *data = instance_data (instance);
  return !data->broken && !data->running && !data->applying_pack_update;
}

static void
mesh_instance_class_init (MeshInstanceClass *klass)
{
  GObjectClass *object = G_OBJECT_CLASS (klass);
  object->dispose = dispose_instance;
  object->finalize = finalize_instance;
  klass->can_launch = can_launch_default;
  const GType type = G_TYPE_FROM_CLASS (klass);
  signals[PROPERTIES_CHANGED] = g_signal_new ("properties-changed", type, G_SIGNAL_RUN_LAST,
                                              0, NULL, NULL, NULL, G_TYPE_NONE, 0);
  signals[LAUNCH_TASK_CHANGED] = g_signal_new ("launch-task-changed", type, G_SIGNAL_RUN_LAST,
                                               0, NULL, NULL, NULL, G_TYPE_NONE, 1, MESH_TYPE_LAUNCH_TASK);
  signals[RUNNING_STATUS_CHANGED] = g_signal_new ("running-status-changed", type, G_SIGNAL_RUN_LAST,
                                                  0, NULL, NULL, NULL, G_TYPE_NONE, 1, G_TYPE_BOOLEAN);
  signals[STATUS_CHANGED] = g_signal_new ("status-changed", type, G_SIGNAL_RUN_LAST,
                                          0, NULL, NULL, NULL, G_TYPE_NONE, 2, G_TYPE_INT, G_TYPE_INT);
}

static void
mesh_instance_init (MeshInstance *instance)
{
  (void) instance;
}

void
mesh_instance_initialize (MeshInstance *instance, const gchar *root, const MeshInstanceSettings *settings)
{
  MeshInstancePrivate *data = instance_data (instance);
  g_return_if_fail (data->root == NULL);
  data->root = mesh_fs_absolute (root);
  data->id = g_path_get_basename (data->root);
  if (settings)
    data->settings = *settings;
}

const gchar *
mesh_instance_root (MeshInstance *instance)
{
  return instance_data (instance)->root;
}

const gchar *
mesh_instance_id (MeshInstance *instance)
{
  MeshInstanceClass *klass = MESH_INSTANCE_GET_CLASS (instance);
  return klass->id ? klass->id (instance) : instance_data (instance)->id;
}

const gchar *
mesh_instance_path (MeshInstance *instance, MeshInstancePath path)
{
  MeshInstanceClass *klass = MESH_INSTANCE_GET_CLASS (instance);
  return klass->path ? klass->path (instance, path) : path == MESH_INSTANCE_MODS_ROOT ? NULL
                                                                                      : mesh_instance_root (instance);
}

GVariant *
mesh_instance_get_setting (MeshInstance *instance, const gchar *key)
{
  const MeshInstanceSettings *settings = &instance_data (instance)->settings;
  GVariant *value = settings->get ? settings->get (settings->data, key) : NULL;
  if (!value && settings->get_default)
    value = settings->get_default (settings->data, key);
  return value;
}

gboolean
mesh_instance_set_setting (MeshInstance *instance, const gchar *key, GVariant *value, GError **error)
{
  const MeshInstanceSettings *settings = &instance_data (instance)->settings;
  g_autoptr (GVariant) owned = value ? g_variant_ref_sink (value) : NULL;
  if (settings->set)
    {
      if (!settings->set (settings->data, key, owned, error))
        return FALSE;
      if (g_str_equal (key, "name") || g_str_equal (key, "iconKey") || g_str_equal (key, "lastLaunchTime") ||
          g_str_equal (key, "ShowGameTime") || g_str_equal (key, "OverrideGameTime") ||
          g_str_equal (key, "GlobalDataPacksEnabled") || g_str_equal (key, "GlobalDataPacksPath"))
        g_signal_emit (instance, signals[PROPERTIES_CHANGED], 0);
      return TRUE;
    }
  g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_NOT_SUPPORTED, "Instance settings are read-only");
  return FALSE;
}

gboolean
mesh_instance_reload (MeshInstance *instance, GError **error)
{
  const MeshInstanceSettings *settings = &instance_data (instance)->settings;
  return !settings->reload || settings->reload (settings->data, error);
}

void
mesh_instance_save (MeshInstance *instance)
{
  MeshInstanceClass *klass = MESH_INSTANCE_GET_CLASS (instance);
  if (klass->save_now)
    klass->save_now (instance);
}

gchar *
mesh_instance_setting_string (MeshInstance *instance, const gchar *key, const gchar *fallback)
{
  g_autoptr (GVariant) value = mesh_instance_get_setting (instance, key);
  return g_strdup (value && g_variant_is_of_type (value, G_VARIANT_TYPE_STRING) ? g_variant_get_string (value, NULL) : fallback);
}

static gboolean
parse_integer (GVariant *value, gint64 *number)
{
  if (value && g_variant_is_of_type (value, G_VARIANT_TYPE_INT64))
    *number = g_variant_get_int64 (value);
  else if (value && g_variant_is_of_type (value, G_VARIANT_TYPE_INT32))
    *number = g_variant_get_int32 (value);
  else if (value && g_variant_is_of_type (value, G_VARIANT_TYPE_STRING))
    return g_ascii_string_to_signed (g_variant_get_string (value, NULL), 10, G_MININT64, G_MAXINT64, number, NULL);
  else
    return FALSE;
  return TRUE;
}

gint64
mesh_instance_setting_integer (MeshInstance *instance, const gchar *key)
{
  g_autoptr (GVariant) value = mesh_instance_get_setting (instance, key);
  gint64 number;
  return parse_integer (value, &number) ? number : 0;
}

gboolean
mesh_instance_setting_boolean (MeshInstance *instance, const gchar *key)
{
  g_autoptr (GVariant) value = mesh_instance_get_setting (instance, key);
  if (value && g_variant_is_of_type (value, G_VARIANT_TYPE_BOOLEAN))
    return g_variant_get_boolean (value);
  if (value && g_variant_is_of_type (value, G_VARIANT_TYPE_STRING))
    {
      const gchar *text = g_variant_get_string (value, NULL);
      return *text && g_ascii_strcasecmp (text, "false") != 0 && !g_str_equal (text, "0");
    }
  gint64 number;
  return parse_integer (value, &number) && number != 0;
}

MeshInstanceStatus
mesh_instance_status (MeshInstance *instance)
{
  return instance_data (instance)->status;
}

void
mesh_instance_invalidate (MeshInstance *instance)
{
  MeshInstancePrivate *data = instance_data (instance);
  if (data->status != MESH_INSTANCE_GONE)
    {
      data->status = MESH_INSTANCE_GONE;
      g_signal_emit (instance, signals[STATUS_CHANGED], 0, MESH_INSTANCE_PRESENT, MESH_INSTANCE_GONE);
    }
}

gboolean
mesh_instance_is_running (MeshInstance *instance)
{
  return instance_data (instance)->running;
}

static gint64
elapsed_seconds (const MeshInstancePrivate *data)
{
  return (g_get_monotonic_time () - data->started) / G_USEC_PER_SEC;
}

gint64
mesh_instance_total_playtime (MeshInstance *instance)
{
  const MeshInstancePrivate *data = instance_data (instance);
  const gint64 total = MAX (0, mesh_instance_setting_integer (instance, "totalTimePlayed"));
  const gint64 current = data->counting ? elapsed_seconds (data) : 0;
  return total > G_MAXINT64 - current ? G_MAXINT64 : total + current;
}

gint64
mesh_instance_last_playtime (MeshInstance *instance)
{
  const MeshInstancePrivate *data = instance_data (instance);
  return data->counting ? elapsed_seconds (data) : mesh_instance_setting_integer (instance, "lastTimePlayed");
}

void
mesh_instance_record_playtime (MeshInstance *instance)
{
  MeshInstancePrivate *data = instance_data (instance);
  if (!data->counting)
    return;
  const gint64 total = mesh_instance_total_playtime (instance);
  const gint64 last = mesh_instance_last_playtime (instance);
  data->counting = FALSE;
  mesh_instance_set_setting (instance, "totalTimePlayed", g_variant_new_int64 (total), NULL);
  mesh_instance_set_setting (instance, "lastTimePlayed", g_variant_new_int64 (last), NULL);
  g_signal_emit (instance, signals[PROPERTIES_CHANGED], 0);
}

void
mesh_instance_set_running (MeshInstance *instance, gboolean running)
{
  MeshInstancePrivate *data = instance_data (instance);
  running = !!running;
  if (data->running == running)
    return;
  data->running = running;
  if (running && mesh_instance_setting_boolean (instance, "RecordGameTime"))
    {
      data->started = g_get_monotonic_time ();
      data->counting = TRUE;
    }
  else if (!running)
    mesh_instance_record_playtime (instance);
  g_signal_emit (instance, signals[RUNNING_STATUS_CHANGED], 0, running);
}

void
mesh_instance_reset_playtime (MeshInstance *instance)
{
  mesh_instance_set_setting (instance, "totalTimePlayed", NULL, NULL);
  mesh_instance_set_setting (instance, "lastTimePlayed", NULL, NULL);
  g_signal_emit (instance, signals[PROPERTIES_CHANGED], 0);
}

gint64
mesh_instance_last_launch (MeshInstance *instance)
{
  return mesh_instance_setting_integer (instance, "lastLaunchTime");
}

gboolean
mesh_instance_set_last_launch (MeshInstance *instance, gint64 milliseconds, GError **error)
{
  return mesh_instance_set_setting (instance, "lastLaunchTime", g_variant_new_int64 (milliseconds), error);
}

static void
set_flag (MeshInstance *instance, gboolean *field, gboolean value)
{
  if (*field != !!value)
    {
      *field = !!value;
      g_signal_emit (instance, signals[PROPERTIES_CHANGED], 0);
    }
}

void
mesh_instance_set_applying_pack_update (MeshInstance *instance, gboolean applying)
{
  set_flag (instance, &instance_data (instance)->applying_pack_update, applying);
}

gboolean
mesh_instance_is_applying_pack_update (MeshInstance *instance)
{
  return instance_data (instance)->applying_pack_update;
}

void
mesh_instance_set_broken_version (MeshInstance *instance, gboolean broken)
{
  set_flag (instance, &instance_data (instance)->broken, broken);
}

gboolean
mesh_instance_has_broken_version (MeshInstance *instance)
{
  return instance_data (instance)->broken;
}

void
mesh_instance_set_update_available (MeshInstance *instance, gboolean available)
{
  set_flag (instance, &instance_data (instance)->update, available);
}

gboolean
mesh_instance_has_update_available (MeshInstance *instance)
{
  return instance_data (instance)->update;
}

void
mesh_instance_set_crashed (MeshInstance *instance, gboolean crashed)
{
  set_flag (instance, &instance_data (instance)->crashed, crashed);
}

gboolean
mesh_instance_has_crashed (MeshInstance *instance)
{
  return instance_data (instance)->crashed;
}

gchar *
mesh_instance_name (MeshInstance *instance)
{
  return mesh_instance_setting_string (instance, "name", "Unnamed Instance");
}

gchar *
mesh_instance_display_title (MeshInstance *instance)
{
  g_autofree gchar *name = mesh_instance_name (instance);
  g_autoptr (GRegex) spaces = g_regex_new ("[ \n\r\t]+", 0, 0, NULL);
  return g_regex_replace_literal (spaces, name, -1, 0, " ", 0, NULL);
}

gchar *
mesh_instance_window_title (MeshInstance *instance, const gchar *launcher_name)
{
  g_autofree gchar *title = mesh_instance_display_title (instance);
  return g_strconcat (launcher_name, ": ", title, NULL);
}

gchar *
mesh_instance_icon (MeshInstance *instance)
{
  return mesh_instance_setting_string (instance, "iconKey", "default");
}

void
mesh_instance_icon_updated (MeshInstance *instance, const gchar *key)
{
  g_autofree gchar *icon = mesh_instance_icon (instance);
  if (g_strcmp0 (icon, key) == 0)
    g_signal_emit (instance, signals[PROPERTIES_CHANGED], 0);
}

gchar **
mesh_instance_extra_arguments (MeshInstance *instance)
{
  g_autofree gchar *arguments = mesh_instance_setting_string (instance, "JvmArgs", "");
  return mesh_command_split (arguments);
}

guint
mesh_instance_console_limit (MeshInstance *instance)
{
  g_autoptr (GVariant) value = mesh_instance_get_setting (instance, "ConsoleMaxLines");
  gint64 count;
  if (!parse_integer (value, &count) || count < 0 || count > G_MAXINT)
    {
      const MeshInstanceSettings *settings = &instance_data (instance)->settings;
      g_clear_pointer (&value, g_variant_unref);
      value = settings->get_default ? settings->get_default (settings->data, "ConsoleMaxLines") : NULL;
      if (!parse_integer (value, &count) || count < 0 || count > G_MAXINT)
        return 0;
    }
  return (guint) count;
}

gboolean
mesh_instance_stops_on_console_overflow (MeshInstance *instance)
{
  return mesh_instance_setting_boolean (instance, "ConsoleOverflowStop");
}

gchar *
mesh_instance_pack_field (MeshInstance *instance, const gchar *key)
{
  return g_strstrip (mesh_instance_setting_string (instance, key, ""));
}

gchar *
mesh_instance_pack_name (MeshInstance *instance)
{
  g_autofree gchar *recorded = mesh_instance_pack_field (instance, "PackName");
  if (*recorded)
    return g_steal_pointer (&recorded);
  g_autofree gchar *slug = mesh_instance_pack_field (instance, "PackSlug");
  return *slug ? g_steal_pointer (&slug) : mesh_instance_name (instance);
}

gboolean
mesh_instance_is_managed_pack (MeshInstance *instance)
{
  g_autofree gchar *provider = mesh_instance_pack_field (instance, "PackProvider");
  return *provider != 0;
}

gboolean
mesh_instance_has_managed_pack_id (MeshInstance *instance)
{
  g_autofree gchar *id = mesh_instance_pack_field (instance, "PackId");
  return *id && mesh_instance_is_managed_pack (instance);
}

gboolean
mesh_instance_set_pack_update_url (MeshInstance *instance, const gchar *url, GError **error)
{
  g_autofree gchar *value = g_strstrip (g_strdup (url));
  g_autofree gchar *old = mesh_instance_pack_field (instance, "PackUpdateUrl");
  return g_str_equal (value, old) ||
         mesh_instance_set_setting (instance, "PackUpdateUrl", g_variant_new_string (value), error);
}

const gchar *
mesh_instance_description (MeshInstance *instance)
{
  MeshInstanceClass *klass = MESH_INSTANCE_GET_CLASS (instance);
  return klass->description ? klass->description (instance) : "";
}

MeshLogLevel
mesh_instance_guess_level (MeshInstance *instance, const gchar *line, MeshLogLevel fallback)
{
  MeshInstanceClass *klass = MESH_INSTANCE_GET_CLASS (instance);
  return klass->guess_level ? klass->guess_level (instance, line, fallback) : fallback;
}

gboolean
mesh_instance_can_launch (MeshInstance *instance)
{
  return MESH_INSTANCE_GET_CLASS (instance)->can_launch (instance);
}

gboolean
mesh_instance_can_edit (MeshInstance *instance)
{
  MeshInstanceClass *klass = MESH_INSTANCE_GET_CLASS (instance);
  return klass->can_edit && klass->can_edit (instance);
}

gboolean
mesh_instance_can_export (MeshInstance *instance)
{
  MeshInstanceClass *klass = MESH_INSTANCE_GET_CLASS (instance);
  return klass->can_export && klass->can_export (instance);
}

MeshTask *
mesh_instance_create_update_task (MeshInstance *instance, gboolean online)
{
  MeshInstanceClass *klass = MESH_INSTANCE_GET_CLASS (instance);
  return klass->create_update_task ? klass->create_update_task (instance, online) : NULL;
}

MeshLaunchTask *
mesh_instance_create_launch_task (MeshInstance *instance, GObject *session, MeshQuickPlayTarget *quick_play)
{
  MeshInstanceClass *klass = MESH_INSTANCE_GET_CLASS (instance);
  return klass->create_launch_task ? klass->create_launch_task (instance, session, quick_play) : NULL;
}

MeshLaunchTask *
mesh_instance_launch_task (MeshInstance *instance)
{
  return instance_data (instance)->launch_task;
}

MeshLogModel *
mesh_instance_launch_log (MeshInstance *instance)
{
  return instance_data (instance)->launch_log;
}

void
mesh_instance_set_launch_task (MeshInstance *instance, MeshLaunchTask *launch_task)
{
  MeshInstancePrivate *data = instance_data (instance);
  if (g_set_object (&data->launch_task, launch_task))
    {
      if (launch_task)
        g_set_object (&data->launch_log, mesh_launch_task_log_model (launch_task));
      g_signal_emit (instance, signals[LAUNCH_TASK_CHANGED], 0, launch_task);
    }
}

gchar **
mesh_instance_environment (MeshInstance *instance)
{
  MeshInstanceClass *klass = MESH_INSTANCE_GET_CLASS (instance);
  return klass->environment ? klass->environment (instance) : g_new0 (gchar *, 1);
}

gchar **
mesh_instance_traits (MeshInstance *instance)
{
  MeshInstanceClass *klass = MESH_INSTANCE_GET_CLASS (instance);
  return klass->traits ? klass->traits (instance) : g_new0 (gchar *, 1);
}

gchar **
mesh_instance_verbose_description (MeshInstance *instance, GObject *session, MeshQuickPlayTarget *quick_play)
{
  MeshInstanceClass *klass = MESH_INSTANCE_GET_CLASS (instance);
  return klass->verbose_description ? klass->verbose_description (instance, session, quick_play) : g_new0 (gchar *, 1);
}

GHashTable *
mesh_instance_variables (MeshInstance *instance)
{
  MeshInstanceClass *klass = MESH_INSTANCE_GET_CLASS (instance);
  return klass->variables ? klass->variables (instance) : g_hash_table_new_full (g_str_hash, g_str_equal, g_free, g_free);
}

gboolean
mesh_instance_matches_log_path (MeshInstance *instance, const gchar *relative)
{
  MeshInstanceClass *klass = MESH_INSTANCE_GET_CLASS (instance);
  return klass->matches_log_path && klass->matches_log_path (instance, relative);
}

typedef struct
{
  MeshInstance parent;
} MeshNullInstance;

typedef MeshInstanceClass MeshNullInstanceClass;
G_DEFINE_TYPE (MeshNullInstance, mesh_null_instance, MESH_TYPE_INSTANCE)

static const gchar *
null_description (MeshInstance *instance)
{
  (void) instance;
  return _ ("Unknown instance type");
}

static gboolean
null_can_launch (MeshInstance *instance)
{
  (void) instance;
  return FALSE;
}

static gchar **
null_verbose_description (MeshInstance *instance, GObject *session, MeshQuickPlayTarget *quick_play)
{
  (void) instance;
  (void) session;
  (void) quick_play;
  gchar **description = g_new0 (gchar *, 2);
  description[0] = g_strdup ("Null instance - placeholder.");
  return description;
}

static void
mesh_null_instance_class_init (MeshNullInstanceClass *klass)
{
  klass->description = null_description;
  klass->can_launch = null_can_launch;
  klass->verbose_description = null_verbose_description;
}

static void
mesh_null_instance_init (MeshNullInstance *instance)
{
  instance_data (MESH_INSTANCE (instance))->broken = TRUE;
}

MeshInstance *
mesh_null_instance_new (const gchar *root, const MeshInstanceSettings *settings)
{
  MeshInstance *instance = g_object_new (mesh_null_instance_get_type (), NULL);
  mesh_instance_initialize (instance, root, settings);
  return instance;
}
