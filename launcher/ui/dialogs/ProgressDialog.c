#include "ui/Dialogs.h"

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
  gtk_label_set_text (progress_dialog (dialog)->details, details ? details : "");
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
    }
  gtk_widget_set_visible (view->step_scroll, g_hash_table_size (view->rows) > 0);
}

static void
step_progress (MeshTask *task, MeshTask *child, AdwDialog *dialog)
{
  (void) task;
  MeshTaskStepProgress step = {
    .id = (gchar *) mesh_task_id (child),
    .status = (gchar *) mesh_task_status (child),
    .details = (gchar *) mesh_task_details (child),
    .state = mesh_task_state (child),
  };
  mesh_task_progress (child, &step.current, &step.total);
  show_step (progress_dialog (dialog), &step);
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
  (void) state;
  if (key != GDK_KEY_Escape || !progress_dialog (dialog)->skip)
    return FALSE;
  skip_task (NULL, dialog);
  return TRUE;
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
  adw_dialog_set_title (dialog, mesh_tr ("Progress"));
  adw_dialog_set_content_width (dialog, 480);
  adw_dialog_set_follows_content_size (dialog, TRUE);
  adw_dialog_set_can_close (dialog, FALSE);

  GtkWidget *toolbar = adw_toolbar_view_new ();
  GtkWidget *header = adw_header_bar_new ();
  adw_toolbar_view_add_top_bar (ADW_TOOLBAR_VIEW (toolbar), header);
  adw_dialog_set_child (dialog, toolbar);

  GtkBox *box = GTK_BOX (gtk_box_new (GTK_ORIENTATION_VERTICAL, 8));
  gtk_widget_set_margin_start (GTK_WIDGET (box), 16);
  gtk_widget_set_margin_end (GTK_WIDGET (box), 16);
  gtk_widget_set_margin_top (GTK_WIDGET (box), 12);
  gtk_widget_set_margin_bottom (GTK_WIDGET (box), 16);
  adw_toolbar_view_set_content (ADW_TOOLBAR_VIEW (toolbar), GTK_WIDGET (box));

  ProgressDialog *view = g_new0 (ProgressDialog, 1);
  view->completion = g_steal_pointer (&completion);
  view->task = g_object_ref (task);
  view->status = add_label (box);
  view->details = add_label (box);
  gtk_widget_add_css_class (GTK_WIDGET (view->details), "dim-label");
  view->progress = GTK_PROGRESS_BAR (gtk_progress_bar_new ());
  gtk_accessible_update_relation (GTK_ACCESSIBLE (view->progress), GTK_ACCESSIBLE_RELATION_LABELLED_BY, view->status, NULL, -1);
  gtk_box_append (box, GTK_WIDGET (view->progress));
  view->step_scroll = gtk_scrolled_window_new ();
  gtk_scrolled_window_set_policy (GTK_SCROLLED_WINDOW (view->step_scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
  gtk_scrolled_window_set_max_content_height (GTK_SCROLLED_WINDOW (view->step_scroll), 240);
  gtk_scrolled_window_set_propagate_natural_height (GTK_SCROLLED_WINDOW (view->step_scroll), TRUE);
  view->steps = GTK_BOX (gtk_box_new (GTK_ORIENTATION_VERTICAL, 8));
  gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (view->step_scroll), GTK_WIDGET (view->steps));
  gtk_widget_set_visible (view->step_scroll, FALSE);
  gtk_box_append (box, view->step_scroll);
  view->rows = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, NULL);
  g_object_set_data_full (G_OBJECT (dialog), "mesh-progress-dialog", view, progress_dialog_free);

  if (skip_label)
    {
      view->skip = gtk_button_new_with_label (skip_label);
      gtk_widget_set_halign (view->skip, GTK_ALIGN_END);
      gtk_box_append (box, view->skip);
      g_signal_connect_object (view->skip, "clicked", G_CALLBACK (skip_task), dialog, 0);
      GtkEventController *keys = gtk_event_controller_key_new ();
      g_signal_connect_object (keys, "key-pressed", G_CALLBACK (key_pressed), dialog, 0);
      gtk_widget_add_controller (GTK_WIDGET (dialog), keys);
    }

  g_signal_connect_object (task, "status", G_CALLBACK (show_status), dialog, 0);
  g_signal_connect_object (task, "details", G_CALLBACK (show_details), dialog, 0);
  g_signal_connect_object (task, "progress", G_CALLBACK (show_progress), dialog, 0);
  g_signal_connect_object (task, "step-progress", G_CALLBACK (step_progress), dialog, 0);
  g_signal_connect_object (task, "finished", G_CALLBACK (task_finished), dialog, 0);
  show_status (task, mesh_task_status (task), dialog);
  show_details (task, mesh_task_details (task), dialog);
  gint64 current = 0, total = 0;
  mesh_task_progress (task, &current, &total);
  show_progress (task, current, total, dialog);
  g_autoptr (GPtrArray) steps = mesh_task_steps (task);
  for (guint i = 0; i < steps->len; ++i)
    show_step (view, steps->pdata[i]);
  if (cancellable)
    {
      view->cancel_source = g_cancellable_source_new (cancellable);
      g_source_set_callback (view->cancel_source, G_SOURCE_FUNC (cancel_dialog), dialog, NULL);
      g_source_attach (view->cancel_source, g_task_get_context (view->completion));
    }
  adw_dialog_present (dialog, parent);
  g_idle_add_full (G_PRIORITY_DEFAULT_IDLE, start_task, g_object_ref (dialog), g_object_unref);
}

gboolean
mesh_progress_dialog_run_finish (GAsyncResult *result, GError **error)
{
  return g_task_propagate_boolean (G_TASK (result), error);
}
