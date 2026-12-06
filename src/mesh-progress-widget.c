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

#include <adwaita.h>

#include "mesh-widgets.h"

typedef struct
{
  GtkLabel *status;
  GtkProgressBar *bar;
  MeshTask *task;
} ProgressWidgets;

static void
clear_task (ProgressWidgets *progress)
{
  if (progress->task)
    {
      g_signal_handlers_disconnect_by_data (progress->task, progress);
      g_clear_object (&progress->task);
    }
}

static void
free_progress (gpointer data)
{
  ProgressWidgets *progress = data;
  clear_task (progress);
  g_free (progress);
}

static void
update_status (MeshTask *task, const gchar *status, ProgressWidgets *progress)
{
  (void) task;
  gtk_label_set_text (progress->status, status ? status : "");
}

static void
update_progress (MeshTask *task, gint64 current, gint64 total, ProgressWidgets *progress)
{
  mesh_task_progress_bar_update (progress->bar, current, total,
                                 total <= 0 && mesh_task_state (task) == MESH_TASK_RUNNING);
}

static void
sync_progress (MeshTask *task, ProgressWidgets *progress)
{
  gint64 current, total;
  mesh_task_progress (task, &current, &total);
  update_progress (task, current, total, progress);
}

static void
task_finished (MeshTask *task, ProgressWidgets *progress)
{
  const GError *error = mesh_task_error (task);
  if (error)
    update_status (task, error->message, progress);
  sync_progress (task, progress);
}

GtkWidget *
mesh_progress_widget_new (void)
{
  GtkWidget *widget = adw_bin_new ();
  GtkWidget *box = gtk_box_new (GTK_ORIENTATION_VERTICAL, 6);
  ProgressWidgets *progress = g_new0 (ProgressWidgets, 1);
  progress->status = GTK_LABEL (gtk_label_new (NULL));
  gtk_label_set_xalign (progress->status, 0.0f);
  gtk_label_set_wrap (progress->status, TRUE);
  gtk_box_append (GTK_BOX (box), GTK_WIDGET (progress->status));

  progress->bar = GTK_PROGRESS_BAR (gtk_progress_bar_new ());
  gtk_accessible_update_relation (GTK_ACCESSIBLE (progress->bar), GTK_ACCESSIBLE_RELATION_LABELLED_BY,
                                  progress->status, NULL, -1);
  gtk_box_append (GTK_BOX (box), GTK_WIDGET (progress->bar));
  gtk_widget_set_valign (box, GTK_ALIGN_START);
  adw_bin_set_child (ADW_BIN (widget), box);

  g_object_set_data_full (G_OBJECT (widget), "mesh-progress-widget", progress, free_progress);
  return widget;
}

void
mesh_progress_widget_start (GtkWidget *widget, MeshTask *task)
{
  g_autoptr (MeshTask) task_ref = g_object_ref (task);
  ProgressWidgets *progress = g_object_get_data (G_OBJECT (widget), "mesh-progress-widget");

  clear_task (progress);
  progress->task = g_object_ref (task_ref);
  g_signal_connect (task_ref, "started", G_CALLBACK (sync_progress), progress);
  g_signal_connect (task_ref, "finished", G_CALLBACK (task_finished), progress);
  g_signal_connect (task_ref, "status", G_CALLBACK (update_status), progress);
  g_signal_connect (task_ref, "progress", G_CALLBACK (update_progress), progress);

  update_status (task_ref, mesh_task_status (task_ref), progress);
  sync_progress (task_ref, progress);
  if (mesh_task_state (task_ref) != MESH_TASK_RUNNING)
    mesh_task_start (task_ref);
}

static void
quit_on_finish (MeshTask *task, GMainLoop *loop)
{
  (void) task;
  g_main_loop_quit (loop);
}

gboolean
mesh_progress_widget_exec (GtkWidget *widget, MeshTask *task)
{
  g_autoptr (MeshTask) task_ref = g_object_ref (task);
  g_autoptr (GMainLoop) loop = g_main_loop_new (NULL, FALSE);
  gulong handler = g_signal_connect (task_ref, "finished", G_CALLBACK (quit_on_finish), loop);

  mesh_progress_widget_start (widget, task_ref);
  if (mesh_task_state (task_ref) == MESH_TASK_RUNNING)
    g_main_loop_run (loop);

  g_signal_handler_disconnect (task_ref, handler);
  return mesh_task_state (task_ref) == MESH_TASK_SUCCEEDED;
}
