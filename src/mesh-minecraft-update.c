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

#include "mesh-minecraft-update.h"

#include "mesh-folders-task.h"
#ifdef MESH_MINECRAFT_HTTP
#include "mesh-asset-update-task.h"
#include "mesh-fml-libraries-task.h"
#include "mesh-libraries-task.h"
#include "mesh-net-job.h"
#endif

struct _MeshMinecraftUpdate
{
  MeshTask parent_instance;
  MeshMinecraftInstance *instance;
  MeshTask *child;
  gboolean online;
  gboolean assets_started;
  guint libraries_downloaded;
  guint library_count;
};

G_DEFINE_FINAL_TYPE (MeshMinecraftUpdate, mesh_minecraft_update, MESH_TYPE_TASK)

static void
finalize (GObject *object)
{
  MeshMinecraftUpdate *self = MESH_MINECRAFT_UPDATE (object);
  g_clear_object (&self->instance);
  g_clear_object (&self->child);
  G_OBJECT_CLASS (mesh_minecraft_update_parent_class)->finalize (object);
}

static void
complete (MeshMinecraftUpdate *self, gboolean ok, const GError *error)
{
  MeshTask *task = MESH_TASK (self);
  if (g_cancellable_is_cancelled (mesh_task_cancellable (task)) ||
      g_error_matches (error, G_IO_ERROR, G_IO_ERROR_CANCELLED))
    mesh_task_aborted (task);
  else if (ok)
    mesh_task_succeed (task);
  else
    mesh_task_fail (task, error);
}

static void
child_progress (MeshTask *child, gint64 current, gint64 total, MeshMinecraftUpdate *self)
{
  (void) child;
  mesh_task_set_progress (MESH_TASK (self), current, total);
}

static void
child_status (MeshTask *child, const gchar *status, MeshMinecraftUpdate *self)
{
  (void) child;
  mesh_task_set_status (MESH_TASK (self), status);
}

static void child_finished (MeshTask *child, MeshMinecraftUpdate *self);

static void
run_child (MeshMinecraftUpdate *self, MeshTask *child)
{
  self->child = child;
  g_signal_connect_object (child, "progress", G_CALLBACK (child_progress), self, 0);
  g_signal_connect_object (child, "status", G_CALLBACK (child_status), self, 0);
  g_signal_connect_object (child, "details", G_CALLBACK (mesh_task_set_details), self, G_CONNECT_SWAPPED);
  g_signal_connect_object (child, "step-progress", G_CALLBACK (mesh_task_update_step), self, G_CONNECT_SWAPPED);
  g_signal_connect_object (child, "finished", G_CALLBACK (child_finished), self, 0);
  mesh_task_set_details (MESH_TASK (self), "");
  mesh_task_start (child);
}

#ifdef MESH_MINECRAFT_HTTP
static void
libraries_progress (guint index, MeshNetPartState state, guint attempt, guint64 received, gint64 total, gpointer data)
{
  (void) index;
  (void) attempt;
  (void) received;
  (void) total;
  MeshMinecraftUpdate *self = data;
  if (state == MESH_NET_PART_SUCCEEDED)
    {
      ++self->libraries_downloaded;
      g_autofree gchar *details = mesh_net_file_count_details (self->libraries_downloaded, self->library_count);
      mesh_task_set_details (MESH_TASK (self), details);
      mesh_task_set_progress (MESH_TASK (self), self->libraries_downloaded, self->library_count);
    }
}

static void
libraries_done (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) source;
  g_autoptr (MeshMinecraftUpdate) self = data;
  g_autoptr (GError) error = NULL;
  g_autoptr (GPtrArray) items = mesh_net_job_run_finish (result, NULL, &error);
  if (!items || g_cancellable_is_cancelled (mesh_task_cancellable (MESH_TASK (self))))
    {
      complete (self, FALSE, error);
      return;
    }
  g_autoptr (MeshLaunchProfile) launch = mesh_minecraft_instance_build_profile (self->instance, &error);
  if (!launch)
    {
      complete (self, FALSE, error);
      return;
    }
  const gchar *root = mesh_minecraft_instance_path (self->instance, MESH_MINECRAFT_ASSETS);
  self->assets_started = TRUE;
  run_child (self, mesh_asset_update_task_new (root, mesh_launch_profile_assets (launch), NULL,
                                               mesh_minecraft_instance_session (self->instance),
                                               mesh_minecraft_instance_cache (self->instance)));
}
#endif

static void
child_finished (MeshTask *child, MeshMinecraftUpdate *self)
{
  MeshTaskState state = mesh_task_state (child);
  const GError *error = mesh_task_error (child);
  g_clear_object (&self->child);
  if (state != MESH_TASK_SUCCEEDED || self->assets_started ||
      g_cancellable_is_cancelled (mesh_task_cancellable (MESH_TASK (self))))
    {
      complete (self, state == MESH_TASK_SUCCEEDED, error);
      return;
    }
  g_autoptr (GError) plan_error = NULL;
  g_autoptr (MeshLaunchProfile) launch = mesh_minecraft_instance_build_profile (self->instance, &plan_error);
  if (!launch || !mesh_launch_profile_main_jar (launch))
    {
      if (!plan_error)
        g_set_error_literal (&plan_error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "Minecraft metadata has no main JAR");
      complete (self, FALSE, plan_error);
      return;
    }
  if (!self->online)
    {
      complete (self, TRUE, NULL);
      return;
    }
#ifdef MESH_MINECRAFT_HTTP
  g_autoptr (GPtrArray) downloads = mesh_minecraft_library_downloads (self->instance, launch, &plan_error);
  if (!downloads)
    {
      complete (self, FALSE, plan_error);
      return;
    }
  mesh_minecraft_queue_fml (self->instance, launch, downloads);
  MeshTask *task = MESH_TASK (self);
  self->libraries_downloaded = 0;
  self->library_count = downloads->len;
  mesh_task_set_status (task, "Downloading Minecraft libraries");
  g_autofree gchar *details = downloads->len ? mesh_net_file_count_details (0, downloads->len) : NULL;
  mesh_task_set_details (task, details);
  mesh_task_set_progress (task, 0, self->library_count);
  mesh_net_job_run_with_steps_async (task, "Minecraft libraries", downloads, mesh_task_cancellable (task),
                                     libraries_progress, self, libraries_done, g_object_ref (self));
#else
  mesh_task_fail_message (MESH_TASK (self), "Minecraft downloads require HTTP support");
#endif
}

static void
execute (MeshTask *task)
{
  MeshMinecraftUpdate *self = MESH_MINECRAFT_UPDATE (task);
  g_autoptr (GError) error = NULL;
  MeshPackProfile *profile = mesh_minecraft_instance_profile (self->instance);
  if ((self->online && !mesh_minecraft_ensure_game_directory (mesh_instance_path (MESH_INSTANCE (self->instance), MESH_INSTANCE_GAME_ROOT), &error)) ||
      !mesh_pack_profile_reload (profile, &error))
    {
      complete (self, FALSE, error);
      return;
    }
  self->assets_started = FALSE;
  run_child (self, mesh_pack_profile_create_update (profile, self->online ? MESH_NET_ONLINE : MESH_NET_OFFLINE, self->online));
}

static gboolean
abort_task (MeshTask *task)
{
  MeshMinecraftUpdate *self = MESH_MINECRAFT_UPDATE (task);
  g_cancellable_cancel (mesh_task_cancellable (task));
  if (self->child)
    mesh_task_abort (self->child);
  return TRUE;
}

static void
mesh_minecraft_update_class_init (MeshMinecraftUpdateClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = finalize;
  MESH_TASK_CLASS (klass)->execute = execute;
  MESH_TASK_CLASS (klass)->abort = abort_task;
}

static void
mesh_minecraft_update_init (MeshMinecraftUpdate *self)
{
  (void) self;
}

MeshTask *
mesh_minecraft_update_new (MeshMinecraftInstance *instance, gboolean online)
{
  MeshMinecraftUpdate *self = g_object_new (MESH_TYPE_MINECRAFT_UPDATE, NULL);
  self->instance = g_object_ref (instance);
  self->online = online;
  return MESH_TASK (self);
}
