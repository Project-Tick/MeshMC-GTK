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

#include "mesh-instance-copy-task.h"
#include "mesh-file-system.h"
#include "mesh-regexp-matcher.h"

typedef struct
{
  MeshInstanceTask parent;
  gchar *source;
  MeshPathMatcher *saves;
  gboolean keep_playtime;
} MeshInstanceCopyTask;

typedef MeshInstanceTaskClass MeshInstanceCopyTaskClass;
G_DEFINE_TYPE (MeshInstanceCopyTask, mesh_instance_copy_task, MESH_TYPE_INSTANCE_TASK)

static gboolean
copy_instance (MeshInstanceTask *task, GCancellable *cancellable, GError **error)
{
  const MeshInstanceCopyTask *copy = (MeshInstanceCopyTask *) task;
  const MeshInstanceTaskOptions *options = mesh_instance_task_options (task);
  return mesh_fs_copy (copy->source, options->staging_path, FALSE, copy->saves ? mesh_path_matcher_filter : NULL, copy->saves, error) &&
         !g_cancellable_set_error_if_cancelled (cancellable, error) &&
         mesh_instance_task_write_config (task, NULL,
                                          copy->keep_playtime ? MESH_INSTANCE_CONFIG_NONE : MESH_INSTANCE_CONFIG_RESET_PLAYTIME, error);
}

static void
mesh_instance_copy_task_finalize (GObject *object)
{
  MeshInstanceCopyTask *task = (MeshInstanceCopyTask *) object;
  g_free (task->source);
  g_clear_pointer (&task->saves, mesh_path_matcher_unref);
  G_OBJECT_CLASS (mesh_instance_copy_task_parent_class)->finalize (object);
}

static void
mesh_instance_copy_task_class_init (MeshInstanceCopyTaskClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = mesh_instance_copy_task_finalize;
  klass->execute = copy_instance;
}

static void
mesh_instance_copy_task_init (MeshInstanceCopyTask *task)
{
  (void) task;
}

MeshInstanceTask *
mesh_instance_copy_task_new (const gchar *source, gboolean copy_saves, gboolean keep_playtime)
{
  MeshInstanceCopyTask *task = g_object_new (mesh_instance_copy_task_get_type (), NULL);
  task->source = mesh_fs_absolute (source);
  task->keep_playtime = keep_playtime;
  if (!copy_saves)
    task->saves = mesh_regexp_matcher_new ("[.]?minecraft/saves", TRUE, NULL);
  return MESH_INSTANCE_TASK (task);
}
