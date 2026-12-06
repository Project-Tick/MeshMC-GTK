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

#include "mesh-widgets.h"

typedef struct
{
  GtkLabel *status;
  GtkLabel *details;
  GtkProgressBar *bar;
} StepWidgets;

static gboolean
pulse (GtkWidget *widget, GdkFrameClock *clock, gpointer data)
{
  gint64 *last_pulse = data;
  gint64 now = gdk_frame_clock_get_frame_time (clock);
  if (now - *last_pulse >= 100 * G_TIME_SPAN_MILLISECOND)
    {
      gtk_progress_bar_pulse (GTK_PROGRESS_BAR (widget));
      *last_pulse = now;
    }
  return G_SOURCE_CONTINUE;
}

void
mesh_task_progress_bar_update (GtkProgressBar *bar, gint64 current, gint64 total, gboolean busy)
{
  GtkWidget *widget = GTK_WIDGET (bar);
  guint tick = GPOINTER_TO_UINT (g_object_get_data (G_OBJECT (bar), "mesh-progress-tick"));
  if (busy)
    {
      if (tick == 0)
        {
          gtk_progress_bar_pulse (bar);
          tick = gtk_widget_add_tick_callback (widget, pulse, g_new0 (gint64, 1), g_free);
          g_object_set_data (G_OBJECT (bar), "mesh-progress-tick", GUINT_TO_POINTER (tick));
        }
      return;
    }
  if (tick != 0)
    {
      gtk_widget_remove_tick_callback (widget, tick);
      g_object_set_data (G_OBJECT (bar), "mesh-progress-tick", NULL);
    }
  gdouble fraction = total > 0 ? CLAMP ((gdouble) current / (gdouble) total, 0.0, 1.0) : 0.0;
  gtk_progress_bar_set_fraction (bar, fraction);
}

GtkWidget *
mesh_task_step_progress_bar_new (void)
{
  GtkWidget *box = gtk_box_new (GTK_ORIENTATION_VERTICAL, 0);
  GtkWidget *labels = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 8);
  StepWidgets *step = g_new0 (StepWidgets, 1);

  step->status = GTK_LABEL (gtk_label_new (NULL));
  gtk_label_set_xalign (step->status, 0.0f);
  gtk_label_set_wrap (step->status, TRUE);
  gtk_label_set_wrap_mode (step->status, PANGO_WRAP_WORD_CHAR);
  gtk_label_set_selectable (step->status, TRUE);
  gtk_widget_add_css_class (GTK_WIDGET (step->status), "caption");
  gtk_widget_set_hexpand (GTK_WIDGET (step->status), TRUE);
  gtk_box_append (GTK_BOX (labels), GTK_WIDGET (step->status));

  step->details = GTK_LABEL (gtk_label_new (NULL));
  gtk_label_set_xalign (step->details, 1.0f);
  gtk_label_set_justify (step->details, GTK_JUSTIFY_RIGHT);
  gtk_label_set_wrap (step->details, TRUE);
  gtk_label_set_wrap_mode (step->details, PANGO_WRAP_WORD_CHAR);
  gtk_label_set_max_width_chars (step->details, 26);
  gtk_label_set_selectable (step->details, TRUE);
  gtk_widget_add_css_class (GTK_WIDGET (step->details), "caption");
  gtk_box_append (GTK_BOX (labels), GTK_WIDGET (step->details));

  step->bar = GTK_PROGRESS_BAR (gtk_progress_bar_new ());
  gtk_progress_bar_set_show_text (step->bar, TRUE);
  gtk_accessible_update_relation (GTK_ACCESSIBLE (step->bar), GTK_ACCESSIBLE_RELATION_LABELLED_BY,
                                  step->status, NULL, -1);
  gtk_box_append (GTK_BOX (box), labels);
  gtk_box_append (GTK_BOX (box), GTK_WIDGET (step->bar));
  g_object_set_data_full (G_OBJECT (box), "mesh-task-step", step, g_free);
  return box;
}

void
mesh_task_step_progress_bar_set_step (GtkWidget *widget, const MeshTaskStepProgress *step)
{
  StepWidgets *row = g_object_get_data (G_OBJECT (widget), "mesh-task-step");
  gtk_label_set_text (row->status, step->status ? step->status : "");
  gtk_label_set_text (row->details, step->details ? step->details : "");
  gtk_widget_set_visible (GTK_WIDGET (row->details), step->details && *step->details);
  gtk_progress_bar_set_show_text (row->bar, step->total > 0);
  mesh_task_progress_bar_update (row->bar, step->current, step->total,
                                 step->total <= 0 && step->state == MESH_TASK_RUNNING);
}
