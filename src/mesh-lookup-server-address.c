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

#include "mesh-lookup-server-address.h"

static void
lookup_finished (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (MeshLaunchStep) step = data;
  MeshQuickPlayTarget *target = g_object_get_data (G_OBJECT (step), "quick-play-target");
  const gchar *address = mesh_quick_play_address (target);
  g_autoptr (GError) error = NULL;
  GList *records = g_resolver_lookup_service_finish (G_RESOLVER (source), result, &error);
  if (g_error_matches (error, G_IO_ERROR, G_IO_ERROR_CANCELLED))
    mesh_task_aborted (MESH_TASK (step));
  else
    {
      if (records)
        {
          GSrvTarget *server = records->data;
          const gchar *host = g_srv_target_get_hostname (server);
          const guint16 port = g_srv_target_get_port (server);
          g_autofree gchar *log = g_strdup_printf ("Resolved server address %s to %s with port %u", address, host, port);
          mesh_launch_step_log (step, MESH_LOG_LAUNCHER, log);
          mesh_quick_play_set_address (target, host, port);
        }
      else
        {
          g_autofree gchar *log = g_strdup_printf ("Could not resolve Minecraft SRV record for %s: %s",
                                                   address, error ? error->message : "No records were returned");
          mesh_launch_step_log (step, MESH_LOG_LAUNCHER, log);
        }
      mesh_task_succeed (MESH_TASK (step));
    }
  g_resolver_free_targets (records);
}

static void
run (MeshLaunchStep *step, gpointer data)
{
  MeshQuickPlayTarget *target = data;
  const gchar *host = mesh_quick_play_address (target);
  if (!host || !*host || g_hostname_is_ip_address (host) ||
      mesh_quick_play_port (target) != MESH_MINECRAFT_DEFAULT_PORT)
    {
      mesh_task_succeed (MESH_TASK (step));
      return;
    }
  g_autoptr (GResolver) resolver = g_resolver_get_default ();
  g_resolver_lookup_service_async (resolver, "minecraft", "tcp", host, mesh_task_cancellable (MESH_TASK (step)),
                                   lookup_finished, g_object_ref (step));
}

static gboolean
cancel (MeshLaunchStep *step, gpointer data)
{
  (void) data;
  g_cancellable_cancel (mesh_task_cancellable (MESH_TASK (step)));
  return TRUE;
}

MeshLaunchStep *
mesh_launch_server_lookup_new (MeshQuickPlayTarget *target)
{
  const MeshLaunchStepOps ops = { .execute = run, .abort = cancel };
  MeshLaunchStep *step = mesh_launch_step_new (&ops, g_object_ref (target), g_object_unref);
  g_object_set_data (G_OBJECT (step), "quick-play-target", target);
  return step;
}
