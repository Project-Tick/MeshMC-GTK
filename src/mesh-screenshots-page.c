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

#include "mesh-desktop-services.h"
#include "mesh-dialogs.h"
#include "mesh-file-system.h"
#include "mesh-pages.h"
#include "mesh-recursive-file-system-watcher.h"
#include "mesh-screenshot.h"
#include "mesh-ui.h"

#ifdef MESH_MINECRAFT_HTTP
#include "mesh-config.h"
#include "mesh-imgur-album-creation.h"
#include "mesh-net-job.h"
#endif

typedef struct
{
  MeshFileWatcher *watcher;
  GListStore *shots;
  GtkMultiSelection *selection;
  GtkWidget *grid;
  GtkWidget *remove, *rename, *copy_image, *copy_files, *upload;
  GtkPopover *menu;
  gchar *directory;
#ifdef MESH_MINECRAFT_HTTP
  SoupSession *session;
  gboolean uploading;
#endif
} ScreenshotsPage;

typedef struct
{
  GtkWidget *page;
  GPtrArray *shots;
} SelectedShots;

static ScreenshotsPage *
view_for (GtkWidget *page)
{
  return g_object_get_data (G_OBJECT (page), "mesh-screenshots");
}

static void
free_view (gpointer data)
{
  ScreenshotsPage *view = data;
  g_object_unref (view->watcher);
  g_object_unref (view->selection);
  g_object_unref (view->shots);
#ifdef MESH_MINECRAFT_HTTP
  g_clear_object (&view->session);
#endif
  g_free (view->directory);
  g_free (view);
}

static void
selection_changed (GtkSelectionModel *selection, guint position, guint count, GtkWidget *page)
{
  (void) position;
  (void) count;
  ScreenshotsPage *view = view_for (page);
  g_autoptr (GtkBitset) selected = gtk_selection_model_get_selection (selection);
  guint64 size = gtk_bitset_get_size (selected);
  gtk_widget_set_sensitive (view->remove, size > 0);
  gtk_widget_set_sensitive (view->rename, size > 0);
  gtk_widget_set_sensitive (view->copy_image, size == 1);
  gtk_widget_set_sensitive (view->copy_files, size > 0);
#ifdef MESH_MINECRAFT_HTTP
  gtk_widget_set_sensitive (view->upload, size > 0 && view->session && !view->uploading);
#endif
}

static GPtrArray *
selected_shots (GtkWidget *page)
{
  ScreenshotsPage *view = view_for (page);
  g_autoptr (GtkBitset) selected = gtk_selection_model_get_selection (GTK_SELECTION_MODEL (view->selection));
  GPtrArray *shots = g_ptr_array_new_with_free_func (g_object_unref);
  GtkBitsetIter iter;
  guint position;
  for (gboolean set = gtk_bitset_iter_init_first (&iter, selected, &position); set; set = gtk_bitset_iter_next (&iter, &position))
    {
      gpointer shot = g_list_model_get_item (G_LIST_MODEL (view->shots), position);
      if (shot)
        g_ptr_array_add (shots, shot);
    }
  return shots;
}

static SelectedShots *
request_new (GtkWidget *page)
{
  SelectedShots *request = g_new0 (SelectedShots, 1);
  request->page = g_object_ref (page);
  request->shots = selected_shots (page);
  return request;
}

static void
request_free (SelectedShots *request)
{
  g_clear_object (&request->page);
  g_ptr_array_unref (request->shots);
  g_free (request);
}

static void
open_folder (GtkButton *button, GtkWidget *page)
{
  (void) button;
  g_autoptr (GError) error = NULL;
  if (!mesh_desktop_open_directory (view_for (page)->directory, &error) && error)
    mesh_custom_message_box_show (page, C_ ("ScreenshotsPage|", "View Folder"), error->message);
}

static void
activate (GtkGridView *grid, guint position, GtkWidget *page)
{
  (void) grid;
  g_autoptr (MeshScreenshot) shot = g_list_model_get_item (G_LIST_MODEL (view_for (page)->shots), position);
  if (shot)
    {
      g_autofree gchar *path = g_file_get_path (mesh_screenshot_file (shot));
      mesh_desktop_open_file (path, NULL);
    }
}

static void
copy_image (GtkButton *button, GtkWidget *page)
{
  (void) button;
  g_autoptr (GPtrArray) shots = selected_shots (page);
  if (!shots->len)
    return;
  g_autoptr (GError) error = NULL;
  g_autoptr (GdkTexture) texture = gdk_texture_new_from_file (mesh_screenshot_file (shots->pdata[0]), &error);
  if (texture)
    gdk_clipboard_set_texture (gtk_widget_get_clipboard (page), texture);
  else
    mesh_custom_message_box_show (page, C_ ("ScreenshotsPage|", "Copy Image"), error->message);
}

static void
copy_files (GtkButton *button, GtkWidget *page)
{
  (void) button;
  g_autoptr (GPtrArray) shots = selected_shots (page);
  if (!shots->len)
    return;
  g_autoptr (GPtrArray) files = g_ptr_array_new ();
  for (guint i = 0; i < shots->len; ++i)
    g_ptr_array_add (files, mesh_screenshot_file (shots->pdata[i]));
  GdkFileList *list = gdk_file_list_new_from_array ((GFile **) files->pdata, files->len);
  gdk_clipboard_set (gtk_widget_get_clipboard (page), GDK_TYPE_FILE_LIST, list);
  g_boxed_free (GDK_TYPE_FILE_LIST, list);
}

static void
delete_answered (GObject *source, GAsyncResult *result, gpointer data)
{
  SelectedShots *request = data;
  if (g_strcmp0 (adw_alert_dialog_choose_finish (ADW_ALERT_DIALOG (source), result), "delete") == 0)
    for (guint i = 0; i < request->shots->len; ++i)
      {
        g_autoptr (GError) error = NULL;
        if (!g_file_delete (mesh_screenshot_file (request->shots->pdata[i]), NULL, &error) && gtk_widget_get_root (request->page))
          mesh_custom_message_box_show (request->page, C_ ("ScreenshotsPage|", "Delete"), error->message);
      }
  request_free (request);
}

static void
delete_screenshots (GtkButton *button, GtkWidget *page)
{
  (void) button;
  SelectedShots *request = request_new (page);
  if (!request->shots->len)
    {
      request_free (request);
      return;
    }
  AdwAlertDialog *dialog = ADW_ALERT_DIALOG (adw_alert_dialog_new (C_ ("ScreenshotsPage|", "Are you sure?"), C_ ("ScreenshotsPage|", "This will delete all selected screenshots.")));
  adw_alert_dialog_add_responses (dialog, "cancel", _ ("No"), "delete", _ ("Yes"), NULL);
  adw_alert_dialog_set_close_response (dialog, "cancel");
  adw_alert_dialog_set_default_response (dialog, "cancel");
  adw_alert_dialog_set_response_appearance (dialog, "delete", ADW_RESPONSE_DESTRUCTIVE);
  adw_alert_dialog_choose (dialog, page, NULL, delete_answered, request);
}

static void
rename_answered (GObject *source, GAsyncResult *result, gpointer data)
{
  SelectedShots *request = data;
  AdwAlertDialog *dialog = ADW_ALERT_DIALOG (source);
  if (g_strcmp0 (adw_alert_dialog_choose_finish (dialog, result), "rename") == 0)
    {
      GtkEditable *field = GTK_EDITABLE (adw_alert_dialog_get_extra_child (dialog));
      g_autofree gchar *name = g_strstrip (g_strdup (gtk_editable_get_text (field)));
      if (*name && !strpbrk (name, "/\\") && g_strcmp0 (name, ".") && g_strcmp0 (name, ".."))
        {
          g_autoptr (GError) error = NULL;
          GFile *file = mesh_screenshot_file (request->shots->pdata[0]);
          g_autoptr (GFile) location = g_file_set_display_name (file, name, NULL, &error);
          if (!location && gtk_widget_get_root (request->page))
            mesh_custom_message_box_show (request->page, C_ ("ScreenshotsPage|", "Rename"), error->message);
        }
    }
  request_free (request);
}

static void
rename_screenshot (GtkButton *button, GtkWidget *page)
{
  (void) button;
  SelectedShots *request = request_new (page);
  if (!request->shots->len)
    {
      request_free (request);
      return;
    }
  g_autofree gchar *base = g_file_get_basename (mesh_screenshot_file (request->shots->pdata[0]));
  AdwAlertDialog *dialog = ADW_ALERT_DIALOG (adw_alert_dialog_new (C_ ("ScreenshotsPage|", "Rename"), NULL));
  GtkWidget *field = gtk_entry_new ();
  gtk_editable_set_text (GTK_EDITABLE (field), base);
  gtk_entry_set_activates_default (GTK_ENTRY (field), TRUE);
  gtk_editable_select_region (GTK_EDITABLE (field), 0, g_utf8_strlen (base, -1) - 4);
  adw_alert_dialog_set_extra_child (dialog, field);
  adw_alert_dialog_add_responses (dialog, "cancel", _ ("Cancel"), "rename", C_ ("ScreenshotsPage|", "Rename"), NULL);
  adw_alert_dialog_set_close_response (dialog, "cancel");
  adw_alert_dialog_set_default_response (dialog, "rename");
  adw_alert_dialog_set_response_appearance (dialog, "rename", ADW_RESPONSE_SUGGESTED);
  adw_alert_dialog_choose (dialog, page, NULL, rename_answered, request);
}

#ifdef MESH_MINECRAFT_HTTP
typedef struct
{
  MeshTask parent;
  SoupSession *session;
  GPtrArray *shots;
  MeshImgurAction *album;
  gchar *link;
} UploadTask;

typedef MeshTaskClass UploadTaskClass;
G_DEFINE_TYPE (UploadTask, upload_task, MESH_TYPE_TASK)

static void
upload_task_finish_error (MeshTask *base, GError *error)
{
  if (g_error_matches (error, G_IO_ERROR, G_IO_ERROR_CANCELLED))
    mesh_task_aborted (base);
  else if (error)
    mesh_task_fail (base, error);
  else
    mesh_task_fail_message (base, C_ ("ScreenshotsPage|", "Unknown error"));
}

static void
album_done (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (MeshTask) base = data;
  UploadTask *self = (UploadTask *) base;
  g_autoptr (GError) error = NULL;
  g_autoptr (MeshNetResponse) body = mesh_net_action_run_finish (MESH_NET_ACTION (source), result, &error);
  const gchar *id = body ? mesh_imgur_action_id (self->album) : NULL;
  if (id && *id)
    {
      self->link = g_strconcat ("https://imgur.com/a/", id, NULL);
      mesh_task_succeed (base);
    }
  else
    upload_task_finish_error (base, error);
}

static void
shots_done (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) source;
  g_autoptr (MeshTask) base = data;
  UploadTask *self = (UploadTask *) base;
  g_autoptr (GError) error = NULL;
  g_autoptr (GPtrArray) replies = mesh_net_job_run_finish (result, NULL, &error);
  if (!replies)
    upload_task_finish_error (base, error);
  else if (self->shots->len == 1)
    {
      self->link = g_strdup (mesh_screenshot_url (self->shots->pdata[0]));
      mesh_task_succeed (base);
    }
  else
    {
      const MeshImgurOptions options = { .user_agent = mesh_build_config.user_agent };
      self->album = mesh_imgur_album_new (self->session, &options, self->shots);
      mesh_task_set_status (base, C_ ("ScreenshotsPage|", "Imgur Album Creation"));
      mesh_task_set_progress (base, 0, 0);
      mesh_net_action_run_async (MESH_NET_ACTION (self->album), mesh_task_cancellable (base), NULL, NULL, album_done, g_object_ref (base));
    }
}

static void
shot_progress (guint index, MeshNetPartState state, guint attempt, guint64 bytes, gint64 total, gpointer data)
{
  (void) index;
  (void) attempt;
  (void) bytes;
  (void) total;
  if (state == MESH_NET_PART_SUCCEEDED)
    {
      gint64 sent, count;
      mesh_task_progress (MESH_TASK (data), &sent, &count);
      mesh_task_set_progress (MESH_TASK (data), sent + 1, count);
    }
}

static void
run_upload (MeshTask *base)
{
  UploadTask *self = (UploadTask *) base;
  const MeshImgurOptions options = { .user_agent = mesh_build_config.user_agent };
  g_autoptr (GPtrArray) actions = g_ptr_array_new_with_free_func (g_object_unref);
  for (guint i = 0; i < self->shots->len; ++i)
    g_ptr_array_add (actions, mesh_imgur_upload_new (self->session, &options, self->shots->pdata[i]));
  mesh_task_set_status (base, C_ ("ScreenshotsPage|", "Screenshot Upload"));
  mesh_task_set_progress (base, 0, self->shots->len);
  mesh_net_job_run_async ("Screenshot Upload", actions, mesh_task_cancellable (base), shot_progress, base, shots_done, g_object_ref (base));
}

static gboolean
abort_upload (MeshTask *base)
{
  g_cancellable_cancel (mesh_task_cancellable (base));
  return TRUE;
}

static void
upload_task_finalize (GObject *object)
{
  UploadTask *self = (UploadTask *) object;
  g_clear_object (&self->session);
  g_clear_pointer (&self->shots, g_ptr_array_unref);
  g_clear_object (&self->album);
  g_free (self->link);
  G_OBJECT_CLASS (upload_task_parent_class)->finalize (object);
}

static void
upload_task_class_init (UploadTaskClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = upload_task_finalize;
  klass->execute = run_upload;
  klass->abort = abort_upload;
}

static void
upload_task_init (UploadTask *self)
{
  (void) self;
}

typedef struct
{
  UploadTask *task;
  GtkWidget *page;
} UploadProgress;

static void
uploaded (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) source;
  UploadProgress *progress = data;
  GtkWidget *page = progress->page;
  ScreenshotsPage *view = view_for (page);
  view->uploading = FALSE;
  selection_changed (GTK_SELECTION_MODEL (view->selection), 0, 0, page);
  g_autoptr (GError) error = NULL;
  gboolean ok = mesh_progress_dialog_run_finish (result, &error);
  if (gtk_widget_get_root (page))
    {
      const gchar *link = progress->task->link;
      if (ok && link)
        {
          mesh_gui_copy_text (page, link);
          g_autofree gchar *escaped = g_markup_escape_text (link, -1);
          g_autofree gchar *message = mesh_format (g_dpgettext2 (GETTEXT_PACKAGE, "ScreenshotsPage|", progress->task->shots->len == 1 ? "The <a href=\"%1\">link  to the uploaded screenshot</a> has been placed in your clipboard." : "The <a href=\"%1\">link  to the uploaded album</a> has been placed in your clipboard."), (const gchar *[]){ escaped, NULL });
          AdwAlertDialog *box = mesh_custom_message_box_new (C_ ("ScreenshotsPage|", "Upload finished"), message, TRUE);
          adw_alert_dialog_add_response (box, "ok", _ ("OK"));
          adw_dialog_present (ADW_DIALOG (box), page);
        }
      else if (!g_error_matches (error, G_IO_ERROR, G_IO_ERROR_CANCELLED))
        mesh_custom_message_box_show (page, C_ ("ScreenshotsPage|", "Failed to upload screenshots!"), error ? error->message : C_ ("ScreenshotsPage|", "Unknown error"));
    }
  g_object_unref (progress->task);
  g_object_unref (page);
  g_free (progress);
}

static void
upload_answered (GObject *source, GAsyncResult *result, gpointer data)
{
  SelectedShots *request = data;
  GtkWidget *page = request->page;
  ScreenshotsPage *view = view_for (page);
  if (g_strcmp0 (adw_alert_dialog_choose_finish (ADW_ALERT_DIALOG (source), result), "upload") == 0 && gtk_widget_get_root (page))
    {
      view->uploading = TRUE;
      selection_changed (GTK_SELECTION_MODEL (view->selection), 0, 0, page);
      UploadProgress *progress = g_new0 (UploadProgress, 1);
      progress->page = g_object_ref (page);
      progress->task = g_object_new (upload_task_get_type (), NULL);
      progress->task->session = g_object_ref (view->session);
      progress->task->shots = g_ptr_array_ref (request->shots);
      mesh_progress_dialog_run_async (page, MESH_TASK (progress->task), NULL, NULL, uploaded, progress);
    }
  request_free (request);
}

static void
upload (GtkButton *button, GtkWidget *page)
{
  (void) button;
  SelectedShots *request = request_new (page);
  if (!request->shots->len)
    {
      request_free (request);
      return;
    }
  g_autofree gchar *number = g_strdup_printf ("%u", request->shots->len);
  g_autofree gchar *question = request->shots->len == 1 ? g_strdup (C_ ("ScreenshotsPage|", "Upload screenshot to imgur.com?")) : mesh_format (C_ ("ScreenshotsPage|", "Upload %1 screenshots to imgur.com?"), (const gchar *[]){ number, NULL });
  AdwAlertDialog *dialog = ADW_ALERT_DIALOG (adw_alert_dialog_new (C_ ("ScreenshotsPage|", "Upload?"), question));
  adw_alert_dialog_add_responses (dialog, "cancel", _ ("No"), "upload", _ ("Yes"), NULL);
  adw_alert_dialog_set_close_response (dialog, "cancel");
  adw_alert_dialog_set_default_response (dialog, "cancel");
  adw_alert_dialog_choose (dialog, page, NULL, upload_answered, request);
}
#endif

static gboolean
png_file (const gchar *path, gpointer data)
{
  (void) data;
  return !strchr (path, '/') && g_str_has_suffix (path, ".png");
}

static void
files_changed (MeshFileWatcher *watcher, GtkWidget *page)
{
  ScreenshotsPage *view = view_for (page);
  g_autoptr (GPtrArray) before = selected_shots (page);
  g_autoptr (GHashTable) selected = g_hash_table_new ((GHashFunc) g_file_hash, (GEqualFunc) g_file_equal);
  for (guint i = 0; i < before->len; ++i)
    g_hash_table_add (selected, mesh_screenshot_file (before->pdata[i]));
  GPtrArray *files = mesh_file_watcher_get_files (watcher);
  g_autoptr (GPtrArray) shots = g_ptr_array_new_with_free_func (g_object_unref);
  GFile *root = mesh_file_watcher_get_root (watcher);
  for (guint i = 0; i < files->len; ++i)
    {
      g_autoptr (GFile) file = g_file_get_child (root, files->pdata[i]);
      if (!g_file_query_exists (file, NULL))
        continue;
      g_ptr_array_add (shots, mesh_screenshot_new (file));
    }
  g_list_store_splice (view->shots, 0, g_list_model_get_n_items (G_LIST_MODEL (view->shots)), shots->pdata, shots->len);
  for (guint i = 0; i < shots->len; ++i)
    if (g_hash_table_contains (selected, mesh_screenshot_file (shots->pdata[i])))
      gtk_selection_model_select_item (GTK_SELECTION_MODEL (view->selection), i, FALSE);
}

static void
opened (GtkWidget *page)
{
  ScreenshotsPage *view = view_for (page);
  mesh_fs_ensure_directory (view->directory, NULL);
  mesh_file_watcher_set_enabled (view->watcher, TRUE);
  files_changed (view->watcher, page);
}

static void
closed (GtkWidget *page)
{
  ScreenshotsPage *view = view_for (page);
  if (view->menu)
    gtk_popover_popdown (view->menu);
  mesh_file_watcher_set_enabled (view->watcher, FALSE);
}

static void
item_setup (GtkSignalListItemFactory *factory, GtkListItem *item, gpointer data)
{
  (void) factory;
  (void) data;
  GtkWidget *box = gtk_box_new (GTK_ORIENTATION_VERTICAL, 6);
  gtk_widget_set_margin_start (box, 8);
  gtk_widget_set_margin_end (box, 8);
  gtk_widget_set_margin_top (box, 8);
  gtk_widget_set_margin_bottom (box, 8);
  GtkWidget *picture = gtk_picture_new ();
  gtk_widget_set_size_request (picture, 128, 128);
  gtk_picture_set_can_shrink (GTK_PICTURE (picture), TRUE);
  gtk_box_append (GTK_BOX (box), picture);
  GtkWidget *label = gtk_label_new (NULL);
  gtk_label_set_max_width_chars (GTK_LABEL (label), 20);
  gtk_label_set_ellipsize (GTK_LABEL (label), PANGO_ELLIPSIZE_MIDDLE);
  gtk_box_append (GTK_BOX (box), label);
  g_object_set_data (G_OBJECT (box), "mesh-screenshot-cell", item);
  gtk_list_item_set_child (item, box);
}

static void
thumbnail (GTask *task, gpointer source, gpointer data, GCancellable *cancel)
{
  (void) source;
  (void) cancel;
  GError *error = NULL;
  GdkPixbuf *pixels = gdk_pixbuf_new_from_file_at_scale (data, 128, 128, TRUE, &error);
  if (pixels)
    g_task_return_pointer (task, pixels, g_object_unref);
  else
    g_task_return_error (task, error);
}

static void
thumbnail_ready (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) data;
  GtkPicture *picture = GTK_PICTURE (source);
  GCancellable *cancel = g_task_get_cancellable (G_TASK (result));
  if (g_object_get_data (source, "mesh-thumbnail-cancel") != cancel)
    return;
  g_autoptr (GdkPixbuf) pixels = g_task_propagate_pointer (G_TASK (result), NULL);
  if (pixels)
    {
      g_autoptr (GdkTexture) texture = gdk_texture_new_for_pixbuf (pixels);
      gtk_picture_set_paintable (picture, GDK_PAINTABLE (texture));
    }
  g_object_set_data (source, "mesh-thumbnail-cancel", NULL);
}

static void
item_bind (GtkSignalListItemFactory *factory, GtkListItem *item, gpointer data)
{
  (void) factory;
  (void) data;
  GtkWidget *box = gtk_list_item_get_child (item);
  GtkWidget *picture = gtk_widget_get_first_child (box);
  GtkLabel *label = GTK_LABEL (gtk_widget_get_last_child (box));
  MeshScreenshot *shot = gtk_list_item_get_item (item);
  GFile *file = mesh_screenshot_file (shot);
  g_autofree gchar *basename = g_file_get_basename (file);
  gtk_label_set_text (label, basename);
  gtk_widget_set_tooltip_text (box, basename);
  GCancellable *cancel = g_cancellable_new ();
  g_object_set_data_full (G_OBJECT (picture), "mesh-thumbnail-cancel", cancel, g_object_unref);
  g_autoptr (GTask) task = g_task_new (picture, cancel, thumbnail_ready, NULL);
  g_task_set_task_data (task, g_file_get_path (file), g_free);
  g_task_run_in_thread (task, thumbnail);
}

static void
item_unbind (GtkSignalListItemFactory *factory, GtkListItem *item, gpointer data)
{
  (void) factory;
  (void) data;
  GtkWidget *picture = gtk_widget_get_first_child (gtk_list_item_get_child (item));
  GCancellable *cancel = g_object_get_data (G_OBJECT (picture), "mesh-thumbnail-cancel");
  if (cancel)
    g_cancellable_cancel (cancel);
  g_object_set_data (G_OBJECT (picture), "mesh-thumbnail-cancel", NULL);
  gtk_picture_set_paintable (GTK_PICTURE (picture), NULL);
}

static gboolean
keyboard (GtkEventControllerKey *keys, guint key, guint code, GdkModifierType mods, GtkWidget *page)
{
  (void) keys;
  (void) code;
  if ((mods & (GDK_CONTROL_MASK | GDK_META_MASK)) && gdk_keyval_to_lower (key) == GDK_KEY_c)
    copy_files (NULL, page);
  else if (key == GDK_KEY_Delete)
    delete_screenshots (NULL, page);
  else if (key == GDK_KEY_F2)
    rename_screenshot (NULL, page);
  else
    return FALSE;
  return TRUE;
}

static void
menu_closed (GtkPopover *menu, GtkWidget *page)
{
  view_for (page)->menu = NULL;
  mesh_gui_remove_closed_popover (menu);
}

static void
context_menu (GtkGestureClick *gesture, gint presses, gdouble x, gdouble y, GtkWidget *page)
{
  (void) gesture;
  (void) presses;
  ScreenshotsPage *view = view_for (page);
  if (view->menu)
    return;
  for (GtkWidget *picked = gtk_widget_pick (view->grid, x, y, GTK_PICK_DEFAULT);
       picked && picked != view->grid; picked = gtk_widget_get_parent (picked))
    {
      GtkListItem *item = g_object_get_data (G_OBJECT (picked), "mesh-screenshot-cell");
      if (item)
        {
          guint position = gtk_list_item_get_position (item);
          GtkSelectionModel *selection = GTK_SELECTION_MODEL (view->selection);
          if (position != GTK_INVALID_LIST_POSITION && !gtk_selection_model_is_selected (selection, position))
            gtk_selection_model_select_item (selection, position, TRUE);
          break;
        }
    }
  view->menu = GTK_POPOVER (gtk_popover_new ());
  GtkBox *list = GTK_BOX (gtk_box_new (GTK_ORIENTATION_VERTICAL, 2));
  GtkWidget *actions[] = { view->upload, view->copy_image, view->copy_files, view->remove, view->rename };
  for (guint i = 0; i < G_N_ELEMENTS (actions); ++i)
    if (actions[i] && gtk_widget_get_sensitive (actions[i]))
      {
        GtkWidget *entry = gtk_button_new_with_label (gtk_button_get_label (GTK_BUTTON (actions[i])));
        gtk_widget_add_css_class (entry, "flat");
        g_signal_connect_swapped (entry, "clicked", G_CALLBACK (gtk_popover_popdown), view->menu);
        g_signal_connect_swapped (entry, "clicked", G_CALLBACK (gtk_widget_activate), actions[i]);
        gtk_box_append (list, entry);
      }
  GtkWidget *folder = gtk_button_new_with_label (C_ ("ScreenshotsPage|", "View Folder"));
  gtk_widget_add_css_class (folder, "flat");
  g_signal_connect_swapped (folder, "clicked", G_CALLBACK (gtk_popover_popdown), view->menu);
  g_signal_connect_object (folder, "clicked", G_CALLBACK (open_folder), page, 0);
  gtk_box_append (list, folder);
  gtk_popover_set_child (view->menu, GTK_WIDGET (list));
  gtk_widget_set_parent (GTK_WIDGET (view->menu), view->grid);
  const GdkRectangle pointing = { (gint) x, (gint) y, 1, 1 };
  gtk_popover_set_pointing_to (view->menu, &pointing);
  g_signal_connect_object (view->menu, "closed", G_CALLBACK (menu_closed), page, 0);
  gtk_popover_popup (view->menu);
}

static GtkWidget *
add_action (GtkBox *bar, const gchar *title, GCallback callback, GtkWidget *page)
{
  GtkWidget *button = gtk_button_new_with_label (g_dpgettext2 (GETTEXT_PACKAGE, "ScreenshotsPage|", title));
  g_signal_connect_object (button, "clicked", callback, page, 0);
  gtk_widget_add_css_class (button, "flat");
  gtk_box_append (bar, button);
  return button;
}

MeshPageSpec
mesh_screenshots_page_new (const gchar *folder, SoupSession *session)
{
  GtkWidget *page = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 8);
  GtkWidget *scroll = gtk_scrolled_window_new ();
  ScreenshotsPage *view = g_new0 (ScreenshotsPage, 1);
  view->directory = g_canonicalize_filename (folder, NULL);
  view->watcher = mesh_file_watcher_new ();
  g_autoptr (GFile) root = g_file_new_for_path (view->directory);
  mesh_file_watcher_set_root (view->watcher, root);
  mesh_file_watcher_set_filter (view->watcher, png_file, NULL, NULL);
  view->shots = g_list_store_new (MESH_TYPE_SCREENSHOT);
  view->selection = gtk_multi_selection_new (G_LIST_MODEL (g_object_ref (view->shots)));
#ifdef MESH_MINECRAFT_HTTP
  view->session = session ? g_object_ref (session) : NULL;
#else
  (void) session;
#endif
  g_object_set_data_full (G_OBJECT (page), "mesh-screenshots", view, free_view);
  GtkBox *actions = GTK_BOX (mesh_action_bar_new (GTK_BOX (page), scroll, "screenshotsToolBar"));
#ifdef MESH_MINECRAFT_HTTP
  view->upload = add_action (actions, NC_ ("ScreenshotsPage|", "Upload"), G_CALLBACK (upload), page);
#endif
  view->copy_image = add_action (actions, NC_ ("ScreenshotsPage|", "Copy Image"), G_CALLBACK (copy_image), page);
  view->copy_files = add_action (actions, NC_ ("ScreenshotsPage|", "Copy File(s)"), G_CALLBACK (copy_files), page);
  view->remove = add_action (actions, NC_ ("ScreenshotsPage|", "Delete"), G_CALLBACK (delete_screenshots), page);
  view->rename = add_action (actions, NC_ ("ScreenshotsPage|", "Rename"), G_CALLBACK (rename_screenshot), page);
  GtkWidget *folder_action = add_action (actions, NC_ ("ScreenshotsPage|", "View Folder"), G_CALLBACK (open_folder), page);
  mesh_action_bar_promote (GTK_WIDGET (actions), folder_action);

  GtkListItemFactory *factory = gtk_signal_list_item_factory_new ();
  g_signal_connect (factory, "setup", G_CALLBACK (item_setup), NULL);
  g_signal_connect (factory, "bind", G_CALLBACK (item_bind), NULL);
  g_signal_connect (factory, "unbind", G_CALLBACK (item_unbind), NULL);
  view->grid = gtk_grid_view_new (GTK_SELECTION_MODEL (g_object_ref (view->selection)), factory);
  gtk_grid_view_set_max_columns (GTK_GRID_VIEW (view->grid), 12);
  g_signal_connect_object (view->grid, "activate", G_CALLBACK (activate), page, 0);
  g_signal_connect_object (view->selection, "selection-changed", G_CALLBACK (selection_changed), page, 0);
  g_signal_connect_object (view->watcher, "files-changed", G_CALLBACK (files_changed), page, 0);
  selection_changed (GTK_SELECTION_MODEL (view->selection), 0, 0, page);

  GtkEventController *keys = gtk_event_controller_key_new ();
  gtk_event_controller_set_propagation_phase (keys, GTK_PHASE_CAPTURE);
  g_signal_connect_object (keys, "key-pressed", G_CALLBACK (keyboard), page, 0);
  gtk_widget_add_controller (view->grid, keys);
  GtkGesture *click = gtk_gesture_click_new ();
  gtk_gesture_single_set_button (GTK_GESTURE_SINGLE (click), GDK_BUTTON_SECONDARY);
  g_signal_connect_object (click, "pressed", G_CALLBACK (context_menu), page, 0);
  gtk_widget_add_controller (view->grid, GTK_EVENT_CONTROLLER (click));

  gtk_widget_set_vexpand (scroll, TRUE);
  gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (scroll), view->grid);
  return (MeshPageSpec){ .id = "screenshots", .title = C_ ("ScreenshotsPage|", "Screenshots"), .help = "Screenshots-management", .content = page, .opened = opened, .closed = closed };
}
