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

#include "mesh-dialogs.h"

typedef struct
{
  GTask *completion;
  GSource *cancel_source;
  MeshTask *task;
  GtkLabel *status;
  GtkLabel *details;
  GtkProgressBar *progress;
  GtkWidget *step_scroll;
  GtkBox *steps;
  GHashTable *rows;
  GtkWidget *skip;
} ProgressDialog;

static ProgressDialog *
progress_dialog (AdwDialog *dialog)
{
  return g_object_get_data (G_OBJECT (dialog), "mesh-progress-dialog");
}

static void
progress_dialog_free (gpointer data)
{
  ProgressDialog *view = data;
  if (view->completion)
    {
      g_task_return_new_error (view->completion, G_IO_ERROR, G_IO_ERROR_CANCELLED, "Progress dialog closed");
      g_object_unref (view->completion);
    }
  if (view->cancel_source)
    {
      g_source_destroy (view->cancel_source);
      g_source_unref (view->cancel_source);
    }
  g_clear_object (&view->task);
  g_hash_table_unref (view->rows);
  g_free (view);
}

static void
show_status (MeshTask *task, const gchar *status, AdwDialog *dialog)
{
  (void) task;
  gtk_label_set_text (progress_dialog (dialog)->status, status ? status : "");
}

static void
show_details (MeshTask *task, const gchar *details, AdwDialog *dialog)
{
  (void) task;
  GtkLabel *label = progress_dialog (dialog)->details;
  gtk_label_set_text (label, details ? details : "");
  gtk_widget_set_visible (GTK_WIDGET (label), details && *details);
}

static void
show_progress (MeshTask *task, gint64 current, gint64 total, AdwDialog *dialog)
{
  (void) task;
  ProgressDialog *view = progress_dialog (dialog);
  gtk_progress_bar_set_show_text (view->progress, total > 0);
  mesh_task_progress_bar_update (view->progress, current, total, total <= 0);
}

static void
show_step (ProgressDialog *view, const MeshTaskStepProgress *step)
{
  GtkWidget *row = g_hash_table_lookup (view->rows, step->id);
  if (step->state != MESH_TASK_RUNNING)
    {
      if (row)
        {
          gtk_box_remove (view->steps, row);
          g_hash_table_remove (view->rows, step->id);
        }
    }
  else
    {
      if (!row)
        {
          row = mesh_task_step_progress_bar_new ();
          gtk_box_append (view->steps, row);
          g_hash_table_insert (view->rows, g_strdup (step->id), row);
        }
      mesh_task_step_progress_bar_set_step (row, step);
      gtk_widget_set_visible (view->step_scroll, TRUE);
    }
}

static void
step_progress (MeshTask *task, const MeshTaskStepProgress *step, AdwDialog *dialog)
{
  (void) task;
  show_step (progress_dialog (dialog), step);
}

static void
complete (GTask *completion, MeshTask *task)
{
  const GError *failure = task ? mesh_task_error (task) : NULL;
  if (g_task_return_error_if_cancelled (completion))
    return;
  if (!task || mesh_task_state (task) == MESH_TASK_SUCCEEDED)
    g_task_return_boolean (completion, TRUE);
  else if (failure)
    g_task_return_error (completion, g_error_copy (failure));
  else
    g_task_return_new_error (completion, G_IO_ERROR, G_IO_ERROR_FAILED, "Task did not succeed");
}

static void
task_finished (MeshTask *task, AdwDialog *dialog)
{
  ProgressDialog *view = progress_dialog (dialog);
  g_autoptr (GTask) completion = g_steal_pointer (&view->completion);
  if (completion)
    {
      if (view->cancel_source)
        g_source_destroy (view->cancel_source);
      complete (completion, task);
      adw_dialog_force_close (dialog);
    }
}

static gboolean
cancel_dialog (GCancellable *cancellable, gpointer data)
{
  (void) cancellable;
  g_autoptr (AdwDialog) dialog = g_object_ref (data);
  ProgressDialog *view = progress_dialog (dialog);
  if (view->completion)
    {
      if (mesh_task_can_abort (view->task))
        mesh_task_abort (view->task);
      task_finished (view->task, dialog);
    }
  return G_SOURCE_REMOVE;
}

static gboolean
start_task (gpointer data)
{
  AdwDialog *dialog = data;
  ProgressDialog *view = progress_dialog (dialog);
  if (view->completion && mesh_task_state (view->task) == MESH_TASK_IDLE)
    if (!mesh_task_start (view->task))
      task_finished (view->task, dialog);
  return G_SOURCE_REMOVE;
}

static void
skip_task (GtkButton *button, AdwDialog *dialog)
{
  (void) button;
  ProgressDialog *view = progress_dialog (dialog);
  if (view->skip && mesh_task_can_abort (view->task))
    mesh_task_abort (view->task);
}

static gboolean
key_pressed (GtkEventControllerKey *controller, guint key, guint code, GdkModifierType state, AdwDialog *dialog)
{
  (void) controller;
  (void) code;
  ProgressDialog *view = progress_dialog (dialog);
  if (key == GDK_KEY_Escape)
    {
      skip_task (NULL, dialog);
      return TRUE;
    }
  if (key == GDK_KEY_Tab && !(state & gtk_accelerator_get_default_mod_mask ()) && !adw_dialog_get_default_widget (dialog))
    {
      adw_dialog_set_default_widget (dialog, view->skip);
      gtk_widget_grab_focus (view->skip);
      return TRUE;
    }
  return FALSE;
}

static GtkLabel *
add_label (GtkBox *box)
{
  GtkLabel *label = GTK_LABEL (gtk_label_new (NULL));
  gtk_label_set_wrap (label, TRUE);
  gtk_label_set_xalign (label, 0.0f);
  gtk_box_append (box, GTK_WIDGET (label));
  return label;
}

void
mesh_progress_dialog_run_async (GtkWidget *parent, MeshTask *task, const gchar *skip_label, GCancellable *cancellable, GAsyncReadyCallback callback, gpointer data)
{
  g_autoptr (GTask) completion = g_task_new (NULL, cancellable, callback, data);
  if (g_task_return_error_if_cancelled (completion))
    return;
  if (!task || mesh_task_state (task) >= MESH_TASK_SUCCEEDED)
    {
      complete (completion, task);
      return;
    }

  AdwDialog *dialog = adw_dialog_new ();
  adw_dialog_set_title (dialog, C_ ("ProgressDialog|", "Please wait..."));
  adw_dialog_set_content_width (dialog, 480);
  adw_dialog_set_can_close (dialog, FALSE);

  GtkWidget *toolbar = adw_toolbar_view_new ();
  GtkWidget *header = adw_header_bar_new ();
  adw_header_bar_set_show_start_title_buttons (ADW_HEADER_BAR (header), FALSE);
  adw_header_bar_set_show_end_title_buttons (ADW_HEADER_BAR (header), FALSE);
  adw_toolbar_view_add_top_bar (ADW_TOOLBAR_VIEW (toolbar), header);
  adw_dialog_set_child (dialog, toolbar);

  GtkBox *box = GTK_BOX (gtk_box_new (GTK_ORIENTATION_VERTICAL, 6));
  gtk_widget_set_margin_start (GTK_WIDGET (box), 12);
  gtk_widget_set_margin_end (GTK_WIDGET (box), 12);
  gtk_widget_set_margin_top (GTK_WIDGET (box), 12);
  gtk_widget_set_margin_bottom (GTK_WIDGET (box), 12);
  adw_toolbar_view_set_content (ADW_TOOLBAR_VIEW (toolbar), GTK_WIDGET (box));

  ProgressDialog *view = g_new0 (ProgressDialog, 1);
  view->completion = g_steal_pointer (&completion);
  view->task = g_object_ref (task);
  GtkBox *labels = GTK_BOX (gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 8));
  gtk_box_append (box, GTK_WIDGET (labels));
  view->status = add_label (labels);
  gtk_label_set_wrap_mode (view->status, PANGO_WRAP_WORD_CHAR);
  gtk_widget_set_hexpand (GTK_WIDGET (view->status), TRUE);
  view->details = add_label (labels);
  gtk_label_set_wrap_mode (view->details, PANGO_WRAP_WORD_CHAR);
  gtk_label_set_xalign (view->details, 1.0f);
  gtk_label_set_justify (view->details, GTK_JUSTIFY_RIGHT);
  gtk_label_set_max_width_chars (view->details, 26);
  view->progress = GTK_PROGRESS_BAR (gtk_progress_bar_new ());
  gtk_widget_set_size_request (GTK_WIDGET (view->progress), -1, 24);
  gtk_accessible_update_relation (GTK_ACCESSIBLE (view->progress), GTK_ACCESSIBLE_RELATION_LABELLED_BY, view->status, NULL, -1);
  gtk_box_append (box, GTK_WIDGET (view->progress));
  view->step_scroll = gtk_scrolled_window_new ();
  gtk_scrolled_window_set_has_frame (GTK_SCROLLED_WINDOW (view->step_scroll), TRUE);
  gtk_scrolled_window_set_policy (GTK_SCROLLED_WINDOW (view->step_scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
  gtk_scrolled_window_set_min_content_height (GTK_SCROLLED_WINDOW (view->step_scroll), 100);
  gtk_scrolled_window_set_max_content_height (GTK_SCROLLED_WINDOW (view->step_scroll), 240);
  gtk_scrolled_window_set_propagate_natural_height (GTK_SCROLLED_WINDOW (view->step_scroll), TRUE);
  gtk_widget_set_vexpand (view->step_scroll, TRUE);
  view->steps = GTK_BOX (gtk_box_new (GTK_ORIENTATION_VERTICAL, 2));
  gtk_widget_set_margin_start (GTK_WIDGET (view->steps), 8);
  gtk_widget_set_margin_end (GTK_WIDGET (view->steps), 8);
  gtk_widget_set_margin_top (GTK_WIDGET (view->steps), 8);
  gtk_widget_set_margin_bottom (GTK_WIDGET (view->steps), 8);
  gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (view->step_scroll), GTK_WIDGET (view->steps));
  gtk_widget_set_visible (view->step_scroll, FALSE);
  gtk_box_append (box, view->step_scroll);
  view->rows = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, NULL);
  g_object_set_data_full (G_OBJECT (dialog), "mesh-progress-dialog", view, progress_dialog_free);

  if (skip_label)
    {
      view->skip = gtk_button_new_with_label (skip_label);
      gtk_box_append (box, view->skip);
      g_signal_connect_object (view->skip, "clicked", G_CALLBACK (skip_task), dialog, 0);
      GtkEventController *keys = gtk_event_controller_key_new ();
      gtk_event_controller_set_propagation_phase (keys, GTK_PHASE_CAPTURE);
      g_signal_connect_object (keys, "key-pressed", G_CALLBACK (key_pressed), dialog, 0);
      gtk_widget_add_controller (GTK_WIDGET (dialog), keys);
      gtk_widget_set_focusable (GTK_WIDGET (view->status), TRUE);
      adw_dialog_set_focus (dialog, GTK_WIDGET (view->status));
    }

  g_signal_connect_object (task, "status", G_CALLBACK (show_status), dialog, 0);
  g_signal_connect_object (task, "details", G_CALLBACK (show_details), dialog, 0);
  g_signal_connect_object (task, "progress", G_CALLBACK (show_progress), dialog, 0);
  g_signal_connect_object (task, "step-progress", G_CALLBACK (step_progress), dialog, 0);
  g_signal_connect_object (task, "finished", G_CALLBACK (task_finished), dialog, 0);
  const gchar *status = mesh_task_status (task);
  show_status (task, *status ? status : C_ ("ProgressDialog|", "Task Status..."), dialog);
  show_details (task, mesh_task_details (task), dialog);
  gint64 current = 0, total = 0;
  mesh_task_progress (task, &current, &total);
  show_progress (task, current, total, dialog);
  g_autoptr (GPtrArray) steps = mesh_task_steps (task);
  gtk_widget_set_visible (view->step_scroll, mesh_task_has_steps (task));
  for (guint i = 0; i < steps->len; ++i)
    show_step (view, steps->pdata[i]);
  if (cancellable)
    {
      view->cancel_source = g_cancellable_source_new (cancellable);
      g_source_set_callback (view->cancel_source, G_SOURCE_FUNC (cancel_dialog), dialog, NULL);
      g_source_attach (view->cancel_source, g_task_get_context (view->completion));
    }
  g_autoptr (GMainContext) context = g_main_context_ref (g_task_get_context (view->completion));
  g_autoptr (GSource) start = g_idle_source_new ();
  g_source_set_callback (start, start_task, g_object_ref (dialog), g_object_unref);
  adw_dialog_present (dialog, parent);
  g_source_attach (start, context);
}

gboolean
mesh_progress_dialog_run_finish (GAsyncResult *result, GError **error)
{
  return g_task_propagate_boolean (G_TASK (result), error);
}
