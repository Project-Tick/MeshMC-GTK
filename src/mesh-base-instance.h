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

#include "mesh-file-system.h"
#include "mesh-message-level.h"

G_BEGIN_DECLS

typedef struct _MeshTask MeshTask;
typedef struct _MeshLaunchTask MeshLaunchTask;
typedef struct _MeshLogModel MeshLogModel;
typedef struct _MeshQuickPlayTarget MeshQuickPlayTarget;

#define MESH_TYPE_INSTANCE (mesh_instance_get_type ())
G_DECLARE_DERIVABLE_TYPE (MeshInstance, mesh_instance, MESH, INSTANCE, GObject)

typedef struct
{
  gpointer data;
  GDestroyNotify destroy;
  GVariant *(*get) (gpointer data, const gchar *key);
  GVariant *(*get_default) (gpointer data, const gchar *key);
  gboolean (*set) (gpointer data, const gchar *key, GVariant *value, GError **error);
  gboolean (*reload) (gpointer data, GError **error);
} MeshInstanceSettings;

typedef enum
{
  MESH_INSTANCE_PRESENT,
  MESH_INSTANCE_GONE
} MeshInstanceStatus;

typedef enum
{
  MESH_INSTANCE_GAME_ROOT,
  MESH_INSTANCE_MODS_ROOT,
  MESH_INSTANCE_CONFIG_ROOT,
  MESH_INSTANCE_LOG_ROOT
} MeshInstancePath;

struct _MeshInstanceClass
{
  GObjectClass parent_class;
  void (*save_now) (MeshInstance *instance);
  const gchar *(*id) (MeshInstance *instance);
  const gchar *(*path) (MeshInstance *instance, MeshInstancePath path);
  MeshLogLevel (*guess_level) (MeshInstance *instance, const gchar *line, MeshLogLevel fallback);
  gboolean (*can_launch) (MeshInstance *instance);
  gboolean (*can_edit) (MeshInstance *instance);
  gboolean (*can_export) (MeshInstance *instance);
  MeshTask *(*create_update_task) (MeshInstance *instance, gboolean online);
  MeshLaunchTask *(*create_launch_task) (MeshInstance *instance, GObject *session, MeshQuickPlayTarget *quick_play);
  gchar **(*environment) (MeshInstance *instance);
  gchar **(*traits) (MeshInstance *instance);
  gchar **(*verbose_description) (MeshInstance *instance, GObject *session, MeshQuickPlayTarget *quick_play);
  GHashTable *(*variables) (MeshInstance *instance);
  gboolean (*matches_log_path) (MeshInstance *instance, const gchar *relative);
  const gchar *(*description) (MeshInstance *instance);
};

/* get callbacks return owned variants. set receives a borrowed variant or NULL to reset a key. */
void mesh_instance_initialize (MeshInstance *instance, const gchar *root, const MeshInstanceSettings *settings);
const gchar *mesh_instance_root (MeshInstance *instance);
const gchar *mesh_instance_id (MeshInstance *instance);
const gchar *mesh_instance_path (MeshInstance *instance, MeshInstancePath path);
GVariant *mesh_instance_get_setting (MeshInstance *instance, const gchar *key);
gchar *mesh_instance_setting_string (MeshInstance *instance, const gchar *key, const gchar *fallback);
gint64 mesh_instance_setting_integer (MeshInstance *instance, const gchar *key);
gboolean mesh_instance_setting_boolean (MeshInstance *instance, const gchar *key);
gboolean mesh_instance_set_setting (MeshInstance *instance, const gchar *key, GVariant *value, GError **error);
gboolean mesh_instance_reload (MeshInstance *instance, GError **error);
void mesh_instance_save (MeshInstance *instance);

const gchar *mesh_instance_description (MeshInstance *instance);
MeshLogLevel mesh_instance_guess_level (MeshInstance *instance, const gchar *line, MeshLogLevel fallback);
gboolean mesh_instance_can_launch (MeshInstance *instance);
gboolean mesh_instance_can_edit (MeshInstance *instance);
gboolean mesh_instance_can_export (MeshInstance *instance);
MeshTask *mesh_instance_create_update_task (MeshInstance *instance, gboolean online);
MeshLaunchTask *mesh_instance_create_launch_task (MeshInstance *instance, GObject *session, MeshQuickPlayTarget *quick_play);
MeshLaunchTask *mesh_instance_launch_task (MeshInstance *instance);
MeshLogModel *mesh_instance_launch_log (MeshInstance *instance);
void mesh_instance_set_launch_task (MeshInstance *instance, MeshLaunchTask *launch_task);
gchar **mesh_instance_environment (MeshInstance *instance);
gchar **mesh_instance_traits (MeshInstance *instance);
gchar **mesh_instance_verbose_description (MeshInstance *instance, GObject *session, MeshQuickPlayTarget *quick_play);
GHashTable *mesh_instance_variables (MeshInstance *instance);
gboolean mesh_instance_matches_log_path (MeshInstance *instance, const gchar *relative);

MeshInstanceStatus mesh_instance_status (MeshInstance *instance);
void mesh_instance_invalidate (MeshInstance *instance);
void mesh_instance_set_running (MeshInstance *instance, gboolean running);
gboolean mesh_instance_is_running (MeshInstance *instance);
void mesh_instance_record_playtime (MeshInstance *instance);
gint64 mesh_instance_total_playtime (MeshInstance *instance);
gint64 mesh_instance_last_playtime (MeshInstance *instance);
void mesh_instance_reset_playtime (MeshInstance *instance);
gint64 mesh_instance_last_launch (MeshInstance *instance);
gboolean mesh_instance_set_last_launch (MeshInstance *instance, gint64 milliseconds, GError **error);
void mesh_instance_set_applying_pack_update (MeshInstance *instance, gboolean applying);
gboolean mesh_instance_is_applying_pack_update (MeshInstance *instance);
void mesh_instance_set_broken_version (MeshInstance *instance, gboolean broken);
gboolean mesh_instance_has_broken_version (MeshInstance *instance);
void mesh_instance_set_update_available (MeshInstance *instance, gboolean available);
gboolean mesh_instance_has_update_available (MeshInstance *instance);
void mesh_instance_set_crashed (MeshInstance *instance, gboolean crashed);
gboolean mesh_instance_has_crashed (MeshInstance *instance);

gchar *mesh_instance_name (MeshInstance *instance);
gchar *mesh_instance_display_title (MeshInstance *instance);
gchar *mesh_instance_window_title (MeshInstance *instance, const gchar *launcher_name);
gchar *mesh_instance_icon (MeshInstance *instance);
void mesh_instance_icon_updated (MeshInstance *instance, const gchar *key);
gchar **mesh_instance_extra_arguments (MeshInstance *instance);
guint mesh_instance_console_limit (MeshInstance *instance);
gboolean mesh_instance_stops_on_console_overflow (MeshInstance *instance);

gchar *mesh_instance_pack_field (MeshInstance *instance, const gchar *key);
gchar *mesh_instance_pack_name (MeshInstance *instance);
gboolean mesh_instance_is_managed_pack (MeshInstance *instance);
gboolean mesh_instance_has_managed_pack_id (MeshInstance *instance);
gboolean mesh_instance_set_pack_update_url (MeshInstance *instance, const gchar *url, GError **error);

G_END_DECLS
