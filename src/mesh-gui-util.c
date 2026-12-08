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

#include <stdio.h>

#include "mesh-dialogs.h"
#include "mesh-theme.h"
#include "mesh-ui.h"

static void
pane_orientation_changed (GtkPaned *paned, GParamSpec *property, gpointer data)
{
  (void) property;
  (void) data;
  g_object_set (paned, "position-set", FALSE, NULL);
}

GtkWidget *
mesh_gui_adaptive_panes (GtkPaned *paned)
{
  AdwBreakpointBin *bin = ADW_BREAKPOINT_BIN (adw_breakpoint_bin_new ());
  gtk_widget_set_vexpand (GTK_WIDGET (bin), TRUE);
  gtk_widget_set_size_request (GTK_WIDGET (bin), 280, 160);
  adw_breakpoint_bin_set_child (bin, GTK_WIDGET (paned));
  AdwBreakpoint *compact = adw_breakpoint_new (adw_breakpoint_condition_parse ("max-width: 520sp or max-width: 520px"));
  adw_breakpoint_add_setters (compact, G_OBJECT (paned), "orientation", GTK_ORIENTATION_VERTICAL, NULL);
  adw_breakpoint_bin_add_breakpoint (bin, compact);
  g_signal_connect (paned, "notify::orientation", G_CALLBACK (pane_orientation_changed), NULL);
  return GTK_WIDGET (bin);
}

static gboolean
unparent_popover (gpointer data)
{
  GtkWidget *popover = data;
  if (gtk_widget_get_parent (popover))
    gtk_widget_unparent (popover);
  g_object_set_data (G_OBJECT (popover), "mesh-closing-popover-parent", NULL);
  return G_SOURCE_REMOVE;
}

void
mesh_gui_remove_closed_popover (GtkPopover *popover)
{
  /* GtkPopoverMenu dismisses itself before resolving the clicked item's action. */
  GtkWidget *parent = gtk_widget_get_parent (GTK_WIDGET (popover));
  if (!parent)
    return;
  g_object_set_data_full (G_OBJECT (popover), "mesh-closing-popover-parent", g_object_ref (parent), g_object_unref);
  g_idle_add_full (G_PRIORITY_DEFAULT_IDLE, unparent_popover, g_object_ref (popover), g_object_unref);
}

void
mesh_gui_configure_text_focus (GdkDisplay *display)
{
  if (display)
    g_object_set (gtk_settings_get_for_display (display),
                  "gtk-entry-select-on-focus", FALSE,
                  "gtk-label-select-on-focus", FALSE, NULL);
}

gboolean
mesh_gui_close_visible_dialog (GtkWindow *window)
{
  AdwDialog *dialog = NULL;
  if (ADW_IS_APPLICATION_WINDOW (window))
    dialog = adw_application_window_get_visible_dialog (ADW_APPLICATION_WINDOW (window));
  else if (ADW_IS_WINDOW (window))
    dialog = adw_window_get_visible_dialog (ADW_WINDOW (window));
  if (!dialog)
    return FALSE;
  adw_dialog_close (dialog);
  return TRUE;
}

static guint32
read_be32 (const guchar *data)
{
  guint32 value;
  memcpy (&value, data, sizeof value);
  return GUINT32_FROM_BE (value);
}

static gboolean
read_qt_geometry (const gchar *encoded, gint *width, gint *height)
{
  gsize length = 0;
  g_autofree guchar *bytes = g_base64_decode (encoded, &length);
  if (length < 46 || read_be32 (bytes) != 0x01D9D0CB)
    return FALSE;
  guint version = (bytes[4] << 8) | bytes[5];
  if (version < 1 || version > 3 || (version == 3 && length < 66))
    return FALSE;
  const guchar *rect = bytes + ((version == 3 && !bytes[44] && !bytes[45]) ? 50 : 24);
  gint64 w = (gint64) (gint32) read_be32 (rect + 8) - (gint32) read_be32 (rect) + 1;
  gint64 h = (gint64) (gint32) read_be32 (rect + 12) - (gint32) read_be32 (rect + 4) + 1;
  if (w <= 0 || h <= 0 || w > G_MAXINT || h > G_MAXINT)
    return FALSE;
  *width = (gint) w;
  *height = (gint) h;
  return TRUE;
}

void
mesh_gui_restore_window_geometry (GtkWindow *window, MeshSettings *settings, const gchar *key)
{
  if (!key || !settings || !mesh_settings_contains (settings, key))
    return;
  g_autoptr (GVariant) setting = mesh_settings_get (settings, key);
  if (!setting || !g_variant_is_of_type (setting, G_VARIANT_TYPE_STRING))
    return;
  const gchar *encoded = g_variant_get_string (setting, NULL);
  gint width = 0, height = 0;
  gint used = 0;
  gboolean native = sscanf (encoded, "%7dx%7d%n", &width, &height, &used) == 2 && encoded[used] == '\0';
  if ((!native && !read_qt_geometry (encoded, &width, &height)) || width <= 0 || height <= 0)
    return;

  GdkDisplay *display = gtk_widget_get_display (GTK_WIDGET (window));
  GListModel *monitors = gdk_display_get_monitors (display);
  gint max_width = 0, max_height = 0;
  for (guint i = 0; i < g_list_model_get_n_items (monitors); ++i)
    {
      g_autoptr (GdkMonitor) monitor = g_list_model_get_item (monitors, i);
      GdkRectangle geometry;
      gdk_monitor_get_geometry (monitor, &geometry);
      max_width = MAX (max_width, geometry.width);
      max_height = MAX (max_height, geometry.height);
    }
  gtk_window_set_default_size (window, max_width > 0 ? MIN (width, max_width) : width,
                               max_height > 0 ? MIN (height, max_height) : height);
}

gboolean
mesh_gui_save_window_geometry (GtkWindow *window, MeshSettings *settings, const gchar *key, GError **error)
{
  if (!key || !settings || !mesh_settings_contains (settings, key))
    return TRUE;
  gint width = gtk_widget_get_width (GTK_WIDGET (window));
  gint height = gtk_widget_get_height (GTK_WIDGET (window));
  if (width <= 0 || height <= 0)
    gtk_window_get_default_size (window, &width, &height);
  if (width <= 0 || height <= 0)
    return TRUE;
  g_autofree gchar *encoded = g_strdup_printf ("%dx%d", width, height);
  return mesh_settings_set (settings, key, g_variant_new_string (encoded), error);
}

void
mesh_gui_set_window_theme (GtkWindow *window, MeshThemeManager *themes)
{
  g_object_set_data_full (G_OBJECT (window), "mesh-window-theme", themes ? g_object_ref (themes) : NULL, g_object_unref);
}

MeshThemeManager *
mesh_gui_window_theme (GtkWindow *window)
{
  return window ? g_object_get_data (G_OBJECT (window), "mesh-window-theme") : NULL;
}

void
mesh_gui_copy_text (GtkWidget *widget, const gchar *text)
{
  gdk_clipboard_set_text (gtk_widget_get_clipboard (widget), text ? text : "");
}

#ifdef MESH_MINECRAFT_HTTP

#include "mesh-config.h"
#include "mesh-paste-upload.h"

typedef struct
{
  MeshTask parent;
  SoupSession *session;
  gchar *text, *token, *link;
} PasteTask;

typedef MeshTaskClass PasteTaskClass;
G_DEFINE_TYPE (PasteTask, paste_task, MESH_TYPE_TASK)

static void
paste_task_dispose (GObject *object)
{
  PasteTask *self = (PasteTask *) object;
  g_clear_object (&self->session);
  G_OBJECT_CLASS (paste_task_parent_class)->dispose (object);
}

static void
paste_task_finalize (GObject *object)
{
  PasteTask *self = (PasteTask *) object;
  g_free (self->text);
  g_free (self->token);
  g_free (self->link);
  G_OBJECT_CLASS (paste_task_parent_class)->finalize (object);
}

static void
paste_progress (guint64 current, gint64 total, gpointer data)
{
  mesh_task_set_progress (MESH_TASK (data), current, total);
}

static void
paste_finished (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (MeshTask) task = data;
  PasteTask *self = (PasteTask *) task;
  g_autoptr (GError) error = NULL;
  g_autoptr (MeshPasteResult) paste = mesh_paste_upload_finish (SOUP_SESSION (source), result, &error);
  if (paste)
    {
      self->link = g_steal_pointer (&paste->link);
      mesh_task_succeed (task);
    }
  else if (g_error_matches (error, G_IO_ERROR, G_IO_ERROR_CANCELLED))
    mesh_task_aborted (task);
  else
    mesh_task_fail (task, error);
}

static void
paste_start (MeshTask *task)
{
  PasteTask *self = (PasteTask *) task;
  mesh_task_set_status (task, _ ("Uploading log..."));
  mesh_task_set_progress (task, 0, 0);
  mesh_paste_upload_async (self->session, self->text, self->token, mesh_build_config.user_agent, mesh_task_cancellable (task),
                           paste_progress, task, paste_finished, g_object_ref (task));
}

static gboolean
paste_abort (MeshTask *task)
{
  g_cancellable_cancel (mesh_task_cancellable (task));
  return TRUE;
}

static void
paste_task_class_init (PasteTaskClass *klass)
{
  G_OBJECT_CLASS (klass)->dispose = paste_task_dispose;
  G_OBJECT_CLASS (klass)->finalize = paste_task_finalize;
  klass->execute = paste_start;
  klass->abort = paste_abort;
}

static void
paste_task_init (PasteTask *self)
{
  (void) self;
}

typedef struct
{
  GWeakRef parent;
  PasteTask *paste;
} PasteDialog;

static void
paste_dialog_free (gpointer data)
{
  PasteDialog *dialog = data;
  g_weak_ref_clear (&dialog->parent);
  g_object_unref (dialog->paste);
  g_free (dialog);
}

static void
paste_dialog_finished (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) source;
  g_autoptr (GTask) task = data;
  PasteDialog *dialog = g_task_get_task_data (task);
  g_autoptr (GtkWidget) parent = g_weak_ref_get (&dialog->parent);
  g_autoptr (GError) error = NULL;
  if (!mesh_progress_dialog_run_finish (result, &error))
    {
      if (parent && gtk_widget_get_root (parent) && !g_error_matches (error, G_IO_ERROR, G_IO_ERROR_CANCELLED))
        mesh_custom_message_box_show (parent, _ ("Upload failed"), error->message);
      g_task_return_error (task, g_steal_pointer (&error));
      return;
    }
  if (parent && gtk_widget_get_root (parent))
    {
      mesh_gui_copy_text (parent, dialog->paste->link);
      g_autofree gchar *escaped = g_markup_escape_text (dialog->paste->link, -1);
      g_autofree gchar *message = mesh_format (_ ("The <a href=\"%1\">link to the uploaded log</a> has been placed in your clipboard."), (const gchar *[]){ escaped, NULL });
      AdwAlertDialog *box = mesh_custom_message_box_new (_ ("Upload finished"), message, TRUE);
      adw_alert_dialog_add_response (box, "ok", _ ("OK"));
      adw_dialog_present (ADW_DIALOG (box), parent);
    }
  g_task_return_pointer (task, g_strdup (dialog->paste->link), g_free);
}

void
mesh_gui_upload_paste_async (GtkWidget *parent, SoupSession *session, MeshSettings *settings, const gchar *text, GCancellable *cancel, GAsyncReadyCallback callback, gpointer data)
{
  g_autoptr (GTask) task = g_task_new (NULL, cancel, callback, data);
  if (g_task_return_error_if_cancelled (task))
    return;
  g_autoptr (GVariant) setting = mesh_settings_get (settings, "PasteEEAPIKey");
  const gchar *token = setting && g_variant_is_of_type (setting, G_VARIANT_TYPE_STRING) ? g_variant_get_string (setting, NULL) : "meshmc";
  if (g_str_equal (token, "meshmc"))
    token = mesh_build_config.paste_ee_key;
  if (strlen (text) > mesh_paste_upload_limit (token))
    {
      const gchar *message = _ ("The log file is too big. You'll have to upload it manually.");
      mesh_custom_message_box_show (parent, _ ("Upload failed"), message);
      g_task_return_new_error (task, G_IO_ERROR, G_IO_ERROR_MESSAGE_TOO_LARGE, "%s", message);
      return;
    }
  PasteDialog *dialog = g_new0 (PasteDialog, 1);
  g_weak_ref_init (&dialog->parent, parent);
  dialog->paste = g_object_new (paste_task_get_type (), NULL);
  dialog->paste->session = g_object_ref (session);
  dialog->paste->text = g_strdup (text);
  dialog->paste->token = g_strdup (token);
  g_task_set_task_data (task, dialog, paste_dialog_free);
  mesh_progress_dialog_run_async (parent, MESH_TASK (dialog->paste), NULL, cancel, paste_dialog_finished, g_steal_pointer (&task));
}

gchar *
mesh_gui_upload_paste_finish (GAsyncResult *result, GError **error)
{
  return g_task_propagate_pointer (G_TASK (result), error);
}
#endif

typedef struct
{
  MeshTask parent;
  MeshInstanceList *instances;
  MeshInstanceTask *child;
  gchar *status;
  gchar *id;
} InstanceStageTask;

typedef MeshTaskClass InstanceStageTaskClass;
G_DEFINE_TYPE (InstanceStageTask, instance_stage_task, MESH_TYPE_TASK)

static void
instance_stage_task_finalize (GObject *object)
{
  InstanceStageTask *self = (InstanceStageTask *) object;
  g_object_unref (self->instances);
  g_object_unref (self->child);
  g_free (self->status);
  g_free (self->id);
  G_OBJECT_CLASS (instance_stage_task_parent_class)->finalize (object);
}

static void
stage_done (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (MeshTask) task = data;
  InstanceStageTask *self = (InstanceStageTask *) task;
  g_autoptr (GError) error = NULL;
  self->id = mesh_instance_list_run_finish (MESH_INSTANCE_LIST (source), result, &error);
  if (self->id)
    mesh_task_succeed (task);
  else if (g_error_matches (error, G_IO_ERROR, G_IO_ERROR_CANCELLED))
    mesh_task_aborted (task);
  else
    mesh_task_fail (task, error);
}

static void
stage_begin (MeshTask *task)
{
  InstanceStageTask *self = (InstanceStageTask *) task;
  mesh_task_set_status (task, self->status);
  mesh_task_set_progress (task, 0, 0);
  mesh_instance_list_run_async (self->instances, self->child, mesh_task_cancellable (task), stage_done, g_object_ref (task));
}

static gboolean
stage_abort (MeshTask *base)
{
  g_cancellable_cancel (mesh_task_cancellable (base));
  return TRUE;
}

static void
instance_stage_task_class_init (InstanceStageTaskClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = instance_stage_task_finalize;
  klass->execute = stage_begin;
  klass->abort = stage_abort;
}

static void
instance_stage_task_init (InstanceStageTask *self)
{
  (void) self;
}

static void
trust_prompt_finished (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) source;
  g_autoptr (GTask) reply = data;
  g_autoptr (GError) error = NULL;
  gboolean approved = mesh_untrusted_mods_dialog_finish (result, &error);
  if (error)
    g_task_return_error (reply, g_steal_pointer (&error));
  else
    g_task_return_boolean (reply, approved);
}

static void
downloads_prompt_finished (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) source;
  g_autoptr (GTask) reply = data;
  g_autoptr (GError) error = NULL;
  g_autoptr (GPtrArray) downloaded = mesh_blocked_mods_dialog_finish (result, &error);
  if (error)
    g_task_return_error (reply, g_steal_pointer (&error));
  else
    g_task_return_boolean (reply, downloaded != NULL);
}

static void
present_pack_prompt (const MeshPackPrompt *prompt, GTask *reply, gpointer data)
{
  g_autoptr (GtkWidget) parent = g_weak_ref_get (data);
  if (!parent || !gtk_widget_get_root (parent))
    {
      g_task_return_new_error (reply, G_IO_ERROR, G_IO_ERROR_CANCELLED, "Modpack window was closed");
      return;
    }
  GCancellable *cancel = g_task_get_cancellable (reply);
  if (prompt->untrusted)
    mesh_untrusted_mods_dialog_choose (parent, prompt->untrusted, cancel, trust_prompt_finished, g_object_ref (reply));
  else
    mesh_blocked_mods_dialog_choose (parent, C_ ("InstanceImportTask|", "Restricted Mods"),
                                     C_ ("InstanceImportTask|", "Download the restricted files in your browser, then click Continue to import them."),
                                     prompt->blocked, prompt->blocked_count, prompt->downloads, cancel, downloads_prompt_finished, g_object_ref (reply));
}

static void
prompt_parent_free (gpointer data)
{
  GWeakRef *parent = data;
  g_weak_ref_clear (parent);
  g_free (parent);
}

static void
stage_dialog_done (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) source;
  g_autoptr (GTask) operation = data;
  InstanceStageTask *self = g_task_get_task_data (operation);
  g_autoptr (GError) error = NULL;
  if (mesh_progress_dialog_run_finish (result, &error))
    g_task_return_pointer (operation, g_strdup (self->id), g_free);
  else
    g_task_return_error (operation, g_steal_pointer (&error));
}

void
mesh_gui_run_instance_task_async (GtkWidget *parent, MeshInstanceList *instances, MeshInstanceTask *child, const gchar *status, const gchar *abort_label, GAsyncReadyCallback callback, gpointer data)
{
  g_autoptr (GTask) operation = g_task_new (NULL, NULL, callback, data);
  InstanceStageTask *task = g_object_new (instance_stage_task_get_type (), NULL);
  task->instances = g_object_ref (instances);
  task->child = g_object_ref (child);
  task->status = g_strdup (status);
  GWeakRef *prompt_parent = g_new0 (GWeakRef, 1);
  g_weak_ref_init (prompt_parent, parent);
  mesh_pack_set_prompt (child, present_pack_prompt, prompt_parent, prompt_parent_free);
  mesh_pack_set_progress_task (child, MESH_TASK (task));
  g_task_set_task_data (operation, task, g_object_unref);
  mesh_progress_dialog_run_async (parent, MESH_TASK (task), abort_label, NULL, stage_dialog_done, g_steal_pointer (&operation));
}

gchar *
mesh_gui_run_instance_task_finish (GAsyncResult *result, GError **error)
{
  return g_task_propagate_pointer (G_TASK (result), error);
}
