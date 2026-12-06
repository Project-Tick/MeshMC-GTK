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

#include "mesh-instance-task.h"
#include "mesh-file-system.h"
#include "mesh-ini-file.h"

typedef struct
{
  MeshInstanceTaskOptions options;
  gboolean active;
} MeshInstanceTaskPrivate;

G_DEFINE_ABSTRACT_TYPE_WITH_PRIVATE (MeshInstanceTask, mesh_instance_task, G_TYPE_OBJECT)

static void
clear_options (MeshInstanceTaskOptions *options)
{
  g_free ((gchar *) options->staging_path);
  g_free ((gchar *) options->name);
  g_free ((gchar *) options->icon);
  g_free ((gchar *) options->group);
  g_free ((gchar *) options->target_directory);
  g_free ((gchar *) options->override_instance);
}

static void
mesh_instance_task_finalize (GObject *object)
{
  MeshInstanceTaskPrivate *priv = mesh_instance_task_get_instance_private (MESH_INSTANCE_TASK (object));
  clear_options (&priv->options);
  G_OBJECT_CLASS (mesh_instance_task_parent_class)->finalize (object);
}

static void
mesh_instance_task_class_init (MeshInstanceTaskClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = mesh_instance_task_finalize;
}

static void
mesh_instance_task_init (MeshInstanceTask *task)
{
  (void) task;
}

void
mesh_instance_task_configure (MeshInstanceTask *task, const MeshInstanceTaskOptions *options)
{
  MeshInstanceTaskPrivate *priv = mesh_instance_task_get_instance_private (task);
  g_return_if_fail (!priv->active);
  const MeshInstanceTaskOptions copy = {
    .staging_path = g_strdup (options->staging_path),
    .name = g_strdup (options->name),
    .icon = g_strdup (options->icon),
    .group = g_strdup (options->group),
    .target_directory = g_strdup (options->target_directory),
    .override_instance = g_strdup (options->override_instance),
  };
  clear_options (&priv->options);
  priv->options = copy;
}

const MeshInstanceTaskOptions *
mesh_instance_task_options (MeshInstanceTask *task)
{
  const MeshInstanceTaskPrivate *priv = mesh_instance_task_get_instance_private (task);
  return &priv->options;
}

static void
execute_task (GTask *async, gpointer source, gpointer data, GCancellable *cancellable)
{
  (void) data;
  MeshInstanceTask *task = MESH_INSTANCE_TASK (source);
  g_autoptr (GError) error = NULL;
  if (!g_cancellable_set_error_if_cancelled (cancellable, &error) &&
      MESH_INSTANCE_TASK_GET_CLASS (task)->execute (task, cancellable, &error))
    {
      g_task_return_boolean (async, TRUE);
      return;
    }
  g_task_return_error (async, g_steal_pointer (&error));
}

static void
task_completed (GObject *source, GParamSpec *parameter, gpointer data)
{
  (void) parameter;
  MeshInstanceTaskPrivate *priv = mesh_instance_task_get_instance_private (data);
  if (g_task_get_completed (G_TASK (source)))
    priv->active = FALSE;
}

void
mesh_instance_task_run_async (MeshInstanceTask *task, GCancellable *cancellable, GAsyncReadyCallback callback, gpointer data)
{
  g_autoptr (GTask) async = g_task_new (task, cancellable, callback, data);
  g_task_set_source_tag (async, mesh_instance_task_run_async);
  MeshInstanceTaskPrivate *priv = mesh_instance_task_get_instance_private (task);
  if (priv->active)
    {
      g_task_return_new_error (async, G_IO_ERROR, G_IO_ERROR_PENDING, "Instance task is already running");
      return;
    }
  if (!priv->options.staging_path || !*priv->options.staging_path)
    {
      g_task_return_new_error (async, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT, "Instance staging directory is missing");
      return;
    }
  priv->active = TRUE;
  g_task_set_check_cancellable (async, FALSE);
  g_signal_connect (async, "notify::completed", G_CALLBACK (task_completed), task);
  g_task_run_in_thread (async, execute_task);
}

gboolean
mesh_instance_task_run_finish (MeshInstanceTask *task, GAsyncResult *result, GError **error)
{
  g_return_val_if_fail (g_task_is_valid (result, task), FALSE);
  return g_task_propagate_boolean (G_TASK (result), error);
}

static void
append_config (GString *contents, const gchar *key, const gchar *value)
{
  if (!value)
    return;
  g_autofree gchar *escaped = mesh_ini_escape (value);
  g_string_append_printf (contents, "%s=%s\n", key, escaped);
}

gboolean
mesh_instance_task_write_config (MeshInstanceTask *task, const gchar *type, MeshInstanceConfigFlags flags, GError **error)
{
  const MeshInstanceTaskOptions *options = mesh_instance_task_options (task);
  const gchar *icon = options->icon;
  if ((flags & MESH_INSTANCE_CONFIG_KEEP_ARCHIVE_ICON) && g_strcmp0 (icon, "default") == 0)
    icon = NULL;
  g_autofree gchar *path = g_build_filename (options->staging_path, "instance.cfg", NULL);
  g_autofree gchar *original = NULL;
  g_autoptr (GError) read_error = NULL;
  if (!g_file_get_contents (path, &original, NULL, &read_error) &&
      !g_error_matches (read_error, G_FILE_ERROR, G_FILE_ERROR_NOENT))
    {
      g_propagate_error (error, g_steal_pointer (&read_error));
      return FALSE;
    }

  g_autoptr (GString) contents = g_string_new (NULL);
  g_auto (GStrv) lines = g_strsplit (original ? original : "", "\n", -1);
  for (gchar **line = lines; *line; ++line)
    {
      if (!**line && !line[1])
        break;
      const gchar *equals = strchr (*line, '=');
      if (equals)
        {
          g_autofree gchar *key = g_strndup (*line, equals - *line);
          g_strstrip (key);
          const gboolean modified_playtime = (flags & MESH_INSTANCE_CONFIG_RESET_PLAYTIME) &&
                                             (g_str_equal (key, "totalTimePlayed") || g_str_equal (key, "lastTimePlayed"));
          if (modified_playtime || (options->name && g_str_equal (key, "name")) ||
              (icon && g_str_equal (key, "iconKey")) || (type && g_str_equal (key, "InstanceType")))
            continue;
        }
      g_string_append_printf (contents, "%s\n", *line);
    }
  append_config (contents, "InstanceType", type);
  append_config (contents, "name", options->name);
  append_config (contents, "iconKey", icon);
  g_autoptr (GBytes) bytes = g_bytes_new_static (contents->str, contents->len);
  return mesh_fs_write (path, bytes, error);
}
