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

#include <qrencode.h>

#include "mesh-auth-request.h"
#include "mesh-auth-step.h"
#include "mesh-capes-model.h"
#include "mesh-config.h"
#include "mesh-desktop-services.h"
#include "mesh-dialogs.h"
#include "mesh-skin-widget.h"

typedef struct
{
  MeshAccountList *accounts;
  MeshSkinsModel *skins;
  MeshCapeCache *cape_cache;
  MeshCapesModel *capes;
  MeshSettings *settings;
  SoupSession *session;
  MeshMinecraftAccount *account;
  MeshMinecraftAccount *login_account;
  MeshTask *login;
  gulong account_signal;
  AdwNavigationSplitView *split;
  AdwNavigationPage *detail;
  GtkListBox *list;
  GtkStack *pages;
  GtkWidget *account_header;
  GtkLabel *account_name;
  GtkPicture *face;
  GtkWidget *account_menu;
  GSimpleActionGroup *actions;
  GtkLabel *login_status;
  GtkButton *verification;
  GtkLabel *verification_code;
  GtkPicture *qr;
  GtkWidget *copy_code;
  GtkWidget *copy_link;
  GtkWidget *fresh_code;
  GtkProgressBar *countdown;
  gchar *code;
  gchar *url;
  guint login_timer;
  gint expires;
  gint remaining;
  GtkEntry *profile_name;
  GtkWidget *create;
  GtkLabel *name_status;
  guint name_timer;
  GCancellable *name_request;
  GtkSingleSelection *skin_selection;
  GtkSingleSelection *cape_selection;
  GtkCheckButton *classic;
  GtkCheckButton *slim;
  MeshSkinWidget *preview;
  GtkWidget *reset;
  GtkWidget *apply;
  GtkWidget *save_skin;
  GtkWidget *skin_panels;
  MeshSkinEntry *current_skin;
  MeshSkinEntry *edited_skin;
  gchar *edited_cape;
  MeshSkinModel model;
  gboolean resetting;
  gboolean rebuilding;
  gchar *initial;
} AccountsDialog;

static AccountsDialog *
view_of (GtkWindow *window)
{
  return g_object_get_data (G_OBJECT (window), "mesh-accounts-dialog");
}

static void update_state (GtkWindow *window);
static void start_login (GtkWindow *window);

static void
disconnect_account (AccountsDialog *view)
{
  if (view->account && view->account_signal)
    g_signal_handler_disconnect (view->account, view->account_signal);
  view->account_signal = 0;
  g_clear_object (&view->account);
}

static void
clear_name_request (AccountsDialog *view)
{
  if (view->name_timer)
    {
      g_source_remove (view->name_timer);
      view->name_timer = 0;
    }
  if (view->name_request)
    g_cancellable_cancel (view->name_request);
  g_clear_object (&view->name_request);
}

static void
free_view (gpointer data)
{
  AccountsDialog *view = data;
  disconnect_account (view);
  if (view->login_timer)
    g_source_remove (view->login_timer);
  if (view->login)
    mesh_task_abort (view->login);
  clear_name_request (view);
  g_clear_object (&view->login);
  g_clear_object (&view->login_account);
  g_clear_object (&view->current_skin);
  g_clear_object (&view->edited_skin);
  g_object_unref (view->accounts);
  g_object_unref (view->skins);
  g_object_unref (view->cape_cache);
  g_object_unref (view->capes);
  g_clear_object (&view->settings);
  g_clear_object (&view->actions);
  g_object_unref (view->session);
  g_free (view->edited_cape);
  g_free (view->url);
  g_free (view->code);
  g_free (view->initial);
  g_free (view);
}

static GtkLabel *
text_label (GtkBox *box, const gchar *text)
{
  GtkWidget *widget = gtk_label_new (text);
  GtkLabel *label = GTK_LABEL (widget);
  gtk_label_set_wrap (label, TRUE);
  gtk_label_set_xalign (label, 0.0f);
  gtk_box_append (box, widget);
  return label;
}

static GtkWidget *
button_new (GtkBox *box, const gchar *title, GCallback callback, GtkWindow *window)
{
  GtkWidget *button = gtk_button_new_with_label (g_dpgettext2 (GETTEXT_PACKAGE, "AccountsDialog|", title));
  gtk_widget_set_halign (button, GTK_ALIGN_START);
  if (box)
    gtk_box_append (box, button);
  g_signal_connect_object (button, "clicked", callback, window, 0);
  return button;
}

static GdkTexture *
face_texture (MeshMinecraftAccount *account)
{
  g_autoptr (GdkPixbuf) pixbuf = mesh_minecraft_account_face (account);
  if (!pixbuf)
    return NULL;
  g_autoptr (GBytes) bytes = gdk_pixbuf_read_pixel_bytes (pixbuf);
  GdkMemoryFormat format = gdk_pixbuf_get_has_alpha (pixbuf) ? GDK_MEMORY_R8G8B8A8 : GDK_MEMORY_R8G8B8;
  return gdk_memory_texture_new (gdk_pixbuf_get_width (pixbuf), gdk_pixbuf_get_height (pixbuf), format,
                                 bytes, gdk_pixbuf_get_rowstride (pixbuf));
}

static const gchar *
account_name (MeshMinecraftAccount *account)
{
  const gchar *profile = mesh_minecraft_account_profile_name (account);
  return *profile ? profile : mesh_minecraft_account_gamertag (account);
}

static void
reload_account_row (MeshMinecraftAccount *account, GtkListBoxRow *row)
{
  GtkWidget *box = gtk_list_box_row_get_child (row);
  GtkPicture *picture = GTK_PICTURE (gtk_widget_get_first_child (box));
  GtkLabel *label = GTK_LABEL (gtk_widget_get_last_child (box));
  gtk_label_set_text (label, account_name (account));
  g_autoptr (GdkTexture) face = face_texture (account);
  gtk_picture_set_paintable (picture, GDK_PAINTABLE (face));
}

static void
reload_accounts (GtkWindow *window)
{
  AccountsDialog *view = view_of (window);
  g_autofree gchar *current = view->account ? g_strdup (mesh_minecraft_account_id (view->account)) : g_strdup (view->initial);
  MeshMinecraftAccount *fallback = mesh_account_list_default (view->accounts);
  view->rebuilding = TRUE;
  GtkWidget *child;
  while ((child = gtk_widget_get_first_child (GTK_WIDGET (view->list))))
    gtk_list_box_remove (view->list, child);

  GtkWidget *add_row = gtk_list_box_row_new ();
  GtkWidget *add = gtk_label_new (C_ ("AccountsDialog|", "Add Microsoft Account"));
  gtk_label_set_xalign (GTK_LABEL (add), 0.0f);
  gtk_list_box_row_set_child (GTK_LIST_BOX_ROW (add_row), add);
  gtk_list_box_append (view->list, add_row);
  GtkListBoxRow *selected = NULL;
  GtkListBoxRow *default_row = NULL;
  GListModel *items = mesh_account_list_model (view->accounts);
  for (guint i = 0; i < g_list_model_get_n_items (items); ++i)
    {
      MeshMinecraftAccount *account = g_list_model_get_item (items, i);
      GtkListBoxRow *row = GTK_LIST_BOX_ROW (gtk_list_box_row_new ());
      GtkWidget *box = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 8);
      GtkWidget *picture = gtk_picture_new ();
      gtk_widget_set_size_request (picture, 28, 28);
      gtk_widget_set_halign (picture, GTK_ALIGN_CENTER);
      gtk_box_append (GTK_BOX (box), picture);
      GtkWidget *name = gtk_label_new (NULL);
      gtk_label_set_xalign (GTK_LABEL (name), 0.0f);
      gtk_label_set_ellipsize (GTK_LABEL (name), PANGO_ELLIPSIZE_END);
      gtk_box_append (GTK_BOX (box), name);
      gtk_list_box_row_set_child (row, box);
      g_object_set_data_full (G_OBJECT (row), "mesh-account", account, g_object_unref);
      g_signal_connect_object (account, "changed", G_CALLBACK (reload_account_row), row, 0);
      gtk_list_box_append (view->list, GTK_WIDGET (row));
      reload_account_row (account, row);
      if (account == fallback)
        default_row = row;
      if (g_strcmp0 (current, mesh_minecraft_account_id (account)) == 0)
        selected = row;
    }
  if (!selected)
    selected = default_row ? default_row : gtk_list_box_get_row_at_index (view->list, 1);
  gtk_list_box_select_row (view->list, selected ? selected : GTK_LIST_BOX_ROW (add_row));
  g_clear_pointer (&view->initial, g_free);
  view->rebuilding = FALSE;
  update_state (window);
}

static void
accounts_changed (GListModel *model, guint position, guint removed, guint added, GtkWindow *window)
{
  (void) model;
  (void) position;
  (void) removed;
  (void) added;
  reload_accounts (window);
}

static void
account_selected (GtkListBox *list, GtkListBoxRow *row, GtkWindow *window)
{
  (void) list;
  if (row && !view_of (window)->rebuilding)
    update_state (window);
}

static void
account_activated (GtkListBox *list, GtkListBoxRow *row, GtkWindow *window)
{
  gtk_list_box_select_row (list, row);
  adw_navigation_split_view_set_show_content (view_of (window)->split, TRUE);
}

static void
verification_cleared (MeshTask *task, GtkWindow *window)
{
  (void) task;
  AccountsDialog *view = view_of (window);
  if (view->login_timer)
    {
      g_source_remove (view->login_timer);
      view->login_timer = 0;
    }
  g_clear_pointer (&view->url, g_free);
  g_clear_pointer (&view->code, g_free);
  gtk_label_set_text (view->verification_code, "");
  gtk_widget_set_visible (GTK_WIDGET (view->verification_code), FALSE);
  gtk_picture_set_paintable (view->qr, NULL);
  gtk_widget_set_visible (GTK_WIDGET (view->qr), FALSE);
  gtk_widget_set_visible (GTK_WIDGET (view->verification), FALSE);
  gtk_widget_set_visible (view->copy_code, FALSE);
  gtk_widget_set_visible (view->copy_link, FALSE);
  gtk_widget_set_visible (GTK_WIDGET (view->countdown), FALSE);
}

static GdkTexture *
qr_texture (const gchar *url)
{
  QRcode *qr = QRcode_encodeString8bit (url, 0, QR_ECLEVEL_M);
  if (!qr)
    return NULL;
  guint unit = MAX (1, 155 / ((guint) qr->width + 8));
  guint side = ((guint) qr->width + 8) * unit;
  guint8 *pixels = g_malloc ((gsize) side * side * 3);
  memset (pixels, 255, (gsize) side * side * 3);
  for (gint y = 0; y < qr->width; ++y)
    for (gint x = 0; x < qr->width; ++x)
      if (qr->data[y * qr->width + x] & 1)
        for (guint line = 0; line < unit; ++line)
          memset (pixels + ((gsize) ((y + 4) * unit + line) * side + (x + 4) * unit) * 3, 0, 3 * unit);
  QRcode_free (qr);
  g_autoptr (GBytes) bytes = g_bytes_new_take (pixels, (gsize) side * side * 3);
  return gdk_memory_texture_new (side, side, GDK_MEMORY_R8G8B8, bytes, side * 3);
}

static gboolean
tick_login (gpointer data)
{
  GtkWindow *window = data;
  AccountsDialog *view = view_of (window);
  --view->remaining;
  gtk_progress_bar_set_fraction (view->countdown, CLAMP ((gdouble) view->remaining / MAX (view->expires, 1), 0.0, 1.0));
  if (view->expires - view->remaining >= 5)
    gtk_widget_set_sensitive (view->fresh_code, TRUE);
  if (view->remaining > 0)
    return G_SOURCE_CONTINUE;
  view->login_timer = 0;
  if (view->login)
    mesh_task_abort (view->login);
  return G_SOURCE_REMOVE;
}

static void
verification_ready (MeshTask *task, const gchar *url, const gchar *code, guint expires, GtkWindow *window)
{
  verification_cleared (task, window);
  AccountsDialog *view = view_of (window);
  view->url = g_strdup (url);
  view->code = g_strdup (code);
  view->remaining = view->expires = (gint) MIN (expires, (guint) G_MAXINT);
  g_autoptr (GdkTexture) qr = qr_texture (url);
  gtk_picture_set_paintable (view->qr, GDK_PAINTABLE (qr));
  gtk_widget_set_visible (GTK_WIDGET (view->qr), qr != NULL);
  gtk_label_set_text (view->verification_code, code);
  gtk_widget_set_visible (GTK_WIDGET (view->verification_code), TRUE);
  gtk_widget_set_visible (GTK_WIDGET (view->verification), TRUE);
  gtk_widget_set_visible (view->copy_code, TRUE);
  gtk_widget_set_visible (view->copy_link, TRUE);
  gtk_widget_set_visible (GTK_WIDGET (view->countdown), TRUE);
  gtk_progress_bar_set_fraction (view->countdown, 1.0);
  gtk_label_set_text (view->login_status, qr
                                              ? C_ ("AccountsDialog|", "Open the verification page or scan the QR code, then enter the code below.")
                                              : C_ ("AccountsDialog|", "Open the verification page, then enter the code below."));
  view->login_timer = g_timeout_add_seconds (1, tick_login, window);
}

static void
login_status (MeshTask *task, const gchar *text, GtkWindow *window)
{
  (void) task;
  AccountsDialog *view = view_of (window);
  if (!view->code)
    gtk_label_set_text (view->login_status, text);
}

static void
login_finished (MeshTask *task, GtkWindow *window)
{
  AccountsDialog *view = view_of (window);
  if (task != view->login)
    return;
  verification_cleared (task, window);
  gtk_widget_set_sensitive (view->fresh_code, TRUE);
  g_clear_object (&view->login);
  g_autoptr (MeshMinecraftAccount) account = g_steal_pointer (&view->login_account);
  if (mesh_task_state (task) == MESH_TASK_SUCCEEDED)
    {
      g_autoptr (GError) error = NULL;
      g_autoptr (MeshMinecraftAccount) saved = mesh_account_list_add (view->accounts, account, &error);
      if (saved)
        {
          if (!mesh_account_list_default (view->accounts))
            mesh_account_list_set_default (view->accounts, saved, NULL);
          disconnect_account (view);
          g_set_str (&view->initial, mesh_minecraft_account_id (saved));
          reload_accounts (window);
        }
      else if (error)
        gtk_label_set_text (view->login_status, error->message);
    }
  else if (mesh_task_error (task))
    gtk_label_set_text (view->login_status, mesh_task_error (task)->message);
}

static void
start_login (GtkWindow *window)
{
  AccountsDialog *view = view_of (window);
  if (view->login)
    {
      g_signal_handlers_disconnect_by_data (view->login, window);
      mesh_task_abort (view->login);
      g_clear_object (&view->login);
    }
  verification_cleared (NULL, window);
  g_clear_object (&view->login_account);
  gtk_widget_set_sensitive (view->fresh_code, FALSE);
  gtk_label_set_text (view->login_status, "");
  view->login_account = mesh_minecraft_account_new ();
  const MeshAccountOptions options = { .operation = MESH_ACCOUNT_LOGIN, .client_id = mesh_build_config.msa_client_id };
  view->login = mesh_account_task_new (view->login_account, view->session, &options);
  g_signal_connect_object (view->login, "verification-code", G_CALLBACK (verification_ready), window, 0);
  g_signal_connect_object (view->login, "verification-cleared", G_CALLBACK (verification_cleared), window, 0);
  g_signal_connect_object (view->login, "status", G_CALLBACK (login_status), window, 0);
  g_signal_connect_object (view->login, "finished", G_CALLBACK (login_finished), window, 0);
  mesh_task_start (view->login);
}

static void
new_code (GtkButton *button, GtkWindow *window)
{
  (void) button;
  start_login (window);
}

static void
copy_value (GtkButton *button, GtkWindow *window)
{
  AccountsDialog *view = view_of (window);
  const gchar *text = GTK_WIDGET (button) == view->copy_link ? view->url : view->code;
  if (text)
    gdk_clipboard_set_text (gtk_widget_get_clipboard (GTK_WIDGET (window)), text);
}

static void
open_verification (GtkButton *button, GtkWindow *window)
{
  copy_value (button, window);
  AccountsDialog *view = view_of (window);
  if (view->url)
    mesh_desktop_open_uri (view->url, NULL);
}

static const gchar *
cape_id (AccountsDialog *view)
{
  return view->edited_cape ? view->edited_cape : mesh_minecraft_account_cape (view->account);
}

static void
update_skin (AccountsDialog *view)
{
  if (!view->account || !view->current_skin)
    return;
  MeshSkinEntry *skin = view->edited_skin ? view->edited_skin : view->current_skin;
  const gchar *cape = cape_id (view);
  GdkPixbuf *cape_image = cape && *cape ? mesh_cape_cache_get (view->cape_cache, cape) : NULL;
  mesh_skin_widget_set_all (view->preview, view->model, mesh_skin_entry_texture (skin, view->model), cape_image);
  g_autoptr (MeshSkinEntry) existing = mesh_skins_model_find_texture (view->skins, mesh_skin_entry_id (skin, view->model));
  gtk_widget_set_sensitive (view->save_skin, existing == NULL);
  gboolean edited = view->edited_skin || view->edited_cape || view->model != mesh_minecraft_account_skin_model (view->account);
  gtk_widget_set_sensitive (view->apply, edited && !mesh_minecraft_account_is_in_use (view->account));
  gtk_widget_set_sensitive (view->reset, edited);
}

static void
cape_ready (MeshCapeCache *cache, const gchar *id, GtkWindow *window)
{
  (void) cache;
  AccountsDialog *view = view_of (window);
  if (view->account && g_strcmp0 (id, cape_id (view)) == 0)
    update_skin (view);
}

static void
reset_skin (GtkButton *button, GtkWindow *window)
{
  (void) button;
  AccountsDialog *view = view_of (window);
  if (!view->account)
    return;
  view->resetting = TRUE;
  g_clear_object (&view->edited_skin);
  g_clear_pointer (&view->edited_cape, g_free);
  view->model = mesh_minecraft_account_skin_model (view->account);
  gtk_check_button_set_active (view->model == MESH_SKIN_SLIM ? view->slim : view->classic, TRUE);
  gtk_single_selection_set_selected (view->skin_selection, GTK_INVALID_LIST_POSITION);
  gtk_single_selection_set_selected (view->cape_selection, GTK_INVALID_LIST_POSITION);
  view->resetting = FALSE;
  update_skin (view);
}

static void
skin_selected (GtkSingleSelection *selected, GParamSpec *property, GtkWindow *window)
{
  (void) property;
  AccountsDialog *view = view_of (window);
  if (!view->resetting)
    {
      g_set_object (&view->edited_skin, gtk_single_selection_get_selected_item (selected));
      update_skin (view);
    }
}

static void
cape_selected (GtkSingleSelection *selected, GParamSpec *property, GtkWindow *window)
{
  (void) property;
  AccountsDialog *view = view_of (window);
  MeshCapeEntry *cape = gtk_single_selection_get_selected_item (selected);
  if (!view->resetting && cape)
    {
      g_set_str (&view->edited_cape, mesh_cape_entry_id (cape));
      update_skin (view);
    }
}

static void
model_toggled (GtkCheckButton *button, GtkWindow *window)
{
  AccountsDialog *view = view_of (window);
  if (!view->resetting && gtk_check_button_get_active (button))
    {
      view->model = button == view->slim ? MESH_SKIN_SLIM : MESH_SKIN_CLASSIC;
      update_skin (view);
    }
}

static void
open_skins (GtkButton *button, GtkWindow *window)
{
  (void) button;
  mesh_desktop_open_directory (mesh_skins_model_directory (view_of (window)->skins), NULL);
}

static void
save_skin (GtkButton *button, GtkWindow *window)
{
  (void) button;
  AccountsDialog *view = view_of (window);
  MeshSkinEntry *skin = view->edited_skin ? view->edited_skin : view->current_skin;
  GBytes *bytes = skin ? mesh_skin_entry_data (skin, view->model) : NULL;
  if (!bytes || !view->account)
    return;
  g_autoptr (GError) error = NULL;
  g_autoptr (MeshSkinEntry) saved = mesh_skins_model_install (view->skins, bytes, account_name (view->account), &error);
  if (!saved && error)
    mesh_custom_message_box_show (GTK_WIDGET (window), _ ("Error"), error->message);
  update_skin (view);
}

static void
account_task_finished (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) source;
  g_autoptr (GtkWindow) window = data;
  g_autoptr (GError) error = NULL;
  if (mesh_progress_dialog_run_finish (result, &error))
    reset_skin (NULL, window);
  else if (error && !g_error_matches (error, G_IO_ERROR, G_IO_ERROR_CANCELLED))
    mesh_custom_message_box_show (GTK_WIDGET (window), _ ("Error"), error->message);
  update_state (window);
}

static void
run_account_operation (GtkWindow *window, const MeshAccountOptions *options)
{
  AccountsDialog *view = view_of (window);
  if (!view->account || mesh_minecraft_account_is_in_use (view->account))
    return;
  g_autoptr (MeshTask) task = mesh_account_task_new (view->account, view->session, options);
  mesh_progress_dialog_run_async (GTK_WIDGET (window), task, NULL, NULL, account_task_finished, g_object_ref (window));
}

static void
apply_skin (GtkButton *button, GtkWindow *window)
{
  (void) button;
  AccountsDialog *view = view_of (window);
  MeshSkinEntry *skin = view->edited_skin ? view->edited_skin : view->current_skin;
  const MeshAccountOptions options = {
    .operation = MESH_ACCOUNT_CHANGE_APPEARANCE,
    .client_id = mesh_build_config.msa_client_id,
    .skin = skin && (view->edited_skin || view->model != mesh_minecraft_account_skin_model (view->account))
                ? mesh_skin_entry_data (skin, view->model)
                : NULL,
    .slim_skin = view->model == MESH_SKIN_SLIM,
    .cape_id = view->edited_cape,
  };
  run_account_operation (window, &options);
}

static void
refresh_account (GSimpleAction *action, GVariant *parameter, gpointer data)
{
  (void) action;
  (void) parameter;
  const MeshAccountOptions options = { .operation = MESH_ACCOUNT_REFRESH, .client_id = mesh_build_config.msa_client_id };
  run_account_operation (GTK_WINDOW (data), &options);
}

static void
set_default (GSimpleAction *action, GVariant *parameter, gpointer data)
{
  (void) action;
  (void) parameter;
  GtkWindow *window = data;
  AccountsDialog *view = view_of (window);
  if (view->account)
    {
      g_autoptr (GError) error = NULL;
      if (!mesh_account_list_set_default (view->accounts, view->account, &error))
        mesh_custom_message_box_show (GTK_WIDGET (window), _ ("Error"), error->message);
      update_state (window);
    }
}

static gboolean
remove_account (GtkWindow *window)
{
  AccountsDialog *view = view_of (window);
  g_autoptr (MeshMinecraftAccount) account = view->account ? g_object_ref (view->account) : NULL;
  if (!account || mesh_minecraft_account_is_in_use (account))
    return FALSE;
  g_autoptr (GError) error = NULL;
  if (mesh_account_list_remove (view->accounts, account, &error))
    return TRUE;
  if (error)
    mesh_custom_message_box_show (GTK_WIDGET (window), _ ("Error"), error->message);
  return FALSE;
}

static void
sign_out (GSimpleAction *action, GVariant *parameter, gpointer data)
{
  (void) action;
  (void) parameter;
  remove_account (GTK_WINDOW (data));
}

static void
enable_account_action (AccountsDialog *view, const gchar *name, gboolean enabled)
{
  GAction *action = g_action_map_lookup_action (G_ACTION_MAP (view->actions), name);
  g_simple_action_set_enabled (G_SIMPLE_ACTION (action), enabled);
}

static GtkWidget *
account_menu_new (GtkWindow *window)
{
  AccountsDialog *view = view_of (window);
  const GActionEntry entries[] = {
    { .name = "set-default", .activate = set_default },
    { .name = "refresh", .activate = refresh_account },
    { .name = "sign-out", .activate = sign_out },
  };
  view->actions = g_simple_action_group_new ();
  g_action_map_add_action_entries (G_ACTION_MAP (view->actions), entries, G_N_ELEMENTS (entries), window);
  gtk_widget_insert_action_group (GTK_WIDGET (window), "account", G_ACTION_GROUP (view->actions));

  g_autoptr (GMenu) menu = g_menu_new ();
  g_autoptr (GMenu) account = g_menu_new ();
  g_menu_append (account, C_ ("AccountsDialog|", "Set as Default"), "account.set-default");
  g_autoptr (GMenuItem) refresh = g_menu_item_new (C_ ("AccountsDialog|", "Refresh Account"), "account.refresh");
  g_menu_item_set_attribute (refresh, "hidden-when", "s", "action-disabled");
  g_menu_append_item (account, refresh);
  g_menu_append_section (menu, NULL, G_MENU_MODEL (account));
  g_autoptr (GMenu) session = g_menu_new ();
  g_menu_append (session, C_ ("AccountsDialog|", "Sign Out"), "account.sign-out");
  g_menu_append_section (menu, NULL, G_MENU_MODEL (session));

  GtkWidget *button = gtk_menu_button_new ();
  gtk_widget_set_name (button, "account-actions");
  gtk_menu_button_set_icon_name (GTK_MENU_BUTTON (button), "view-more-symbolic");
  gtk_menu_button_set_menu_model (GTK_MENU_BUTTON (button), G_MENU_MODEL (menu));
  const gchar *label = C_ ("AccountsDialog|", "Account Actions");
  gtk_widget_set_tooltip_text (button, label);
  gtk_accessible_update_property (GTK_ACCESSIBLE (button), GTK_ACCESSIBLE_PROPERTY_LABEL, label, -1);
  return button;
}

static void
sign_in_again (GtkButton *button, GtkWindow *window)
{
  (void) button;
  AccountsDialog *view = view_of (window);
  if (remove_account (window))
    gtk_list_box_select_row (view->list, gtk_list_box_get_row_at_index (view->list, 0));
}

static void
get_minecraft (GtkButton *button, GtkWindow *window)
{
  (void) button;
  (void) window;
  mesh_desktop_open_uri ("https://www.minecraft.net/store/minecraft-java-bedrock-edition-pc", NULL);
}

typedef struct
{
  GWeakRef window;
  GCancellable *cancel;
  gchar *name;
} NameCheck;

static void
name_state (AccountsDialog *view, gboolean available, const gchar *error)
{
  gtk_widget_set_sensitive (view->create, available);
  gtk_label_set_text (view->name_status, error ? error : "");
  gtk_widget_set_visible (GTK_WIDGET (view->name_status), error && *error);
  gtk_entry_set_icon_from_icon_name (view->profile_name, GTK_ENTRY_ICON_PRIMARY,
                                     available ? "object-select-symbolic" : error ? "dialog-error-symbolic"
                                                                                  : "dialog-question-symbolic");
}

static void
name_checked (GObject *source, GAsyncResult *result, gpointer data)
{
  NameCheck *check = data;
  g_autoptr (GtkWindow) window = g_weak_ref_get (&check->window);
  g_autoptr (MeshAuthReply) reply = mesh_auth_request_finish (SOUP_SESSION (source), result, NULL);
  AccountsDialog *view = window ? view_of (window) : NULL;
  if (view && view->name_request == check->cancel)
    {
      g_clear_object (&view->name_request);
      const gchar *error = C_ ("AccountsDialog|", "Failed to check name availability.");
      g_autofree gchar *detail = NULL;
      gboolean available = FALSE;
      if (reply && reply->status == 200)
        {
          g_autoptr (JsonNode) json = mesh_json_parse (reply->body, TRUE, NULL);
          JsonObject *object = json && JSON_NODE_HOLDS_OBJECT (json) ? json_node_get_object (json) : NULL;
          const gchar *status = mesh_account_json_string (object, "status");
          available = g_str_equal (status, "AVAILABLE");
          if (!available)
            {
              const gchar *message = g_str_equal (status, "DUPLICATE")     ? "Minecraft profile with name %1 already exists."
                                     : g_str_equal (status, "NOT_ALLOWED") ? "The name %1 is not allowed."
                                                                           : "Unhandled profile name status: %1";
              const gchar *value = g_str_equal (status, "DUPLICATE") || g_str_equal (status, "NOT_ALLOWED") ? check->name : status;
              detail = mesh_format (g_dpgettext2 (GETTEXT_PACKAGE, "AccountsDialog|", message), (const gchar *const[]){ value, NULL });
            }
        }
      name_state (view, available, available ? NULL : detail ? detail
                                                             : error);
    }
  g_weak_ref_clear (&check->window);
  g_object_unref (check->cancel);
  g_free (check->name);
  g_free (check);
}

static gboolean
check_name (gpointer data)
{
  GtkWindow *window = data;
  AccountsDialog *view = view_of (window);
  view->name_timer = 0;
  if (!view->account)
    return G_SOURCE_REMOVE;
  const gchar *name = gtk_editable_get_text (GTK_EDITABLE (view->profile_name));
  g_autoptr (JsonObject) record = mesh_minecraft_account_write (view->account);
  const gchar *token = mesh_account_data_token (record, "ygg");
  if (!token || !*token)
    {
      name_state (view, FALSE, C_ ("AccountsDialog|", "Failed to check name availability."));
      return G_SOURCE_REMOVE;
    }
  g_autofree gchar *uri = g_strconcat (MESH_MOJANG_SERVICES "/minecraft/profile/name/", name, "/available", NULL);
  g_autoptr (SoupMessage) request = soup_message_new ("GET", uri);
  g_autofree gchar *authorization = g_strconcat ("Bearer ", token, NULL);
  SoupMessageHeaders *headers = soup_message_get_request_headers (request);
  soup_message_headers_replace (headers, "Authorization", authorization);
  soup_message_headers_replace (headers, "Accept", "application/json");
  view->name_request = g_cancellable_new ();
  NameCheck *check = g_new0 (NameCheck, 1);
  g_weak_ref_init (&check->window, window);
  check->name = g_strdup (name);
  check->cancel = g_object_ref (view->name_request);
  mesh_auth_request_async (view->session, request, view->name_request, name_checked, check);
  return G_SOURCE_REMOVE;
}

static void
profile_entry_changed (GtkEditable *entry, GtkWindow *window)
{
  AccountsDialog *view = view_of (window);
  clear_name_request (view);
  const gchar *name = gtk_editable_get_text (entry);
  if (!g_regex_match_simple ("^[A-Za-z0-9_]{3,16}$", name, 0, 0))
    {
      name_state (view, FALSE, *name ? C_ ("AccountsDialog|", "Name is too short - must be between 3 and 16 characters long.") : NULL);
      return;
    }
  name_state (view, FALSE, NULL);
  view->name_timer = g_timeout_add (1000, check_name, window);
}

static void
create_profile (GtkButton *button, GtkWindow *window)
{
  (void) button;
  AccountsDialog *view = view_of (window);
  const MeshAccountOptions options = { .operation = MESH_ACCOUNT_CREATE_PROFILE,
                                       .client_id = mesh_build_config.msa_client_id,
                                       .profile_name = gtk_editable_get_text (GTK_EDITABLE (view->profile_name)) };
  run_account_operation (window, &options);
}

static void
current_account_changed (MeshMinecraftAccount *account, GtkWindow *window)
{
  (void) account;
  update_state (window);
}

static void
update_state (GtkWindow *window)
{
  AccountsDialog *view = view_of (window);
  GtkListBoxRow *row = gtk_list_box_get_selected_row (view->list);
  MeshMinecraftAccount *next = row ? g_object_get_data (G_OBJECT (row), "mesh-account") : NULL;
  gboolean different = view->account != next;
  if (different)
    {
      disconnect_account (view);
      clear_name_request (view);
      gtk_editable_set_text (GTK_EDITABLE (view->profile_name), "");
      if (next)
        {
          view->account = g_object_ref (next);
          view->account_signal = g_signal_connect (next, "changed", G_CALLBACK (current_account_changed), window);
        }
    }

  gtk_widget_set_visible (view->account_header, next != NULL);
  gtk_widget_set_visible (view->account_menu, next != NULL);
  adw_navigation_page_set_title (view->detail, next ? C_ ("AccountsDialog|", "Account Profile") : C_ ("AccountsDialog|", "Add Microsoft Account"));
  if (!next)
    {
      enable_account_action (view, "refresh", FALSE);
      enable_account_action (view, "sign-out", FALSE);
      enable_account_action (view, "set-default", FALSE);
      gtk_stack_set_visible_child_name (view->pages, "login");
      if (!view->login && !gtk_widget_get_sensitive (view->fresh_code))
        start_login (window);
      return;
    }
  g_autoptr (GdkTexture) face = face_texture (next);
  gtk_picture_set_paintable (view->face, GDK_PAINTABLE (face));
  gtk_label_set_text (view->account_name, account_name (next));
  gboolean expired = mesh_minecraft_account_state (next) == MESH_ACCOUNT_EXPIRED;
  gboolean ready = mesh_minecraft_account_state (next) != MESH_ACCOUNT_WORKING && !mesh_minecraft_account_is_in_use (next);
  enable_account_action (view, "refresh", ready && !expired);
  enable_account_action (view, "sign-out", ready);
  enable_account_action (view, "set-default", ready && mesh_account_list_default (view->accounts) != next);
  g_autoptr (JsonObject) record = mesh_minecraft_account_write (next);
  if (expired)
    gtk_stack_set_visible_child_name (view->pages, "expired");
  else if (!mesh_account_data_can_play (record))
    gtk_stack_set_visible_child_name (view->pages, "demo");
  else if (!*mesh_minecraft_account_profile_name (next))
    gtk_stack_set_visible_child_name (view->pages, "setup");
  else
    {
      gtk_stack_set_visible_child_name (view->pages, "profile");
      JsonObject *profile = mesh_account_json_object (record, "profile");
      JsonArray *capes = profile ? mesh_json_require_array (json_object_get_member (profile, "capes"), "capes", NULL) : NULL;
      view->resetting = TRUE;
      mesh_capes_model_set_profile (view->capes, capes);
      mesh_minecraft_account_cache_capes (next, view->cape_cache);
      g_autoptr (GBytes) bytes = mesh_minecraft_account_skin (next);
      MeshSkinEntry *skin = bytes ? mesh_skin_entry_from_bytes (account_name (next), NULL, bytes, NULL) : NULL;
      g_clear_object (&view->current_skin);
      view->current_skin = skin ? skin : mesh_skin_entry_builtin ("Steve", NULL);
      view->resetting = FALSE;
      if (different)
        reset_skin (NULL, window);
      else
        update_skin (view);
    }
}

static void
texture_setup (GtkSignalListItemFactory *factory, GtkListItem *item, gpointer data)
{
  (void) factory;
  (void) data;
  GtkWidget *box = gtk_box_new (GTK_ORIENTATION_VERTICAL, 4);
  GtkWidget *picture = gtk_picture_new ();
  gtk_widget_set_size_request (picture, 44, 44);
  gtk_widget_set_halign (picture, GTK_ALIGN_CENTER);
  gtk_box_append (GTK_BOX (box), picture);
  GtkWidget *label = gtk_label_new (NULL);
  gtk_label_set_ellipsize (GTK_LABEL (label), PANGO_ELLIPSIZE_END);
  gtk_label_set_max_width_chars (GTK_LABEL (label), 12);
  gtk_box_append (GTK_BOX (box), label);
  gtk_list_item_set_child (item, box);
}

static void
texture_bind (GtkSignalListItemFactory *factory, GtkListItem *item, gpointer data)
{
  (void) factory;
  (void) data;
  gpointer entry = gtk_list_item_get_item (item);
  GtkWidget *box = gtk_list_item_get_child (item);
  gboolean skin = MESH_IS_SKIN_ENTRY (entry);
  GdkTexture *image = skin ? mesh_skin_entry_preview (entry, MESH_SKIN_CLASSIC) : mesh_cape_entry_preview (entry);
  gtk_picture_set_paintable (GTK_PICTURE (gtk_widget_get_first_child (box)), GDK_PAINTABLE (image));
  gtk_label_set_text (GTK_LABEL (gtk_widget_get_last_child (box)), skin ? mesh_skin_entry_name (entry) : mesh_cape_entry_name (entry));
}

static GtkWidget *
texture_grid (GListModel *items, GtkSingleSelection **selection)
{
  *selection = gtk_single_selection_new (NULL);
  gtk_single_selection_set_autoselect (*selection, FALSE);
  gtk_single_selection_set_can_unselect (*selection, TRUE);
  gtk_single_selection_set_model (*selection, items);
  GtkListItemFactory *factory = gtk_signal_list_item_factory_new ();
  g_signal_connect (factory, "setup", G_CALLBACK (texture_setup), NULL);
  g_signal_connect (factory, "bind", G_CALLBACK (texture_bind), NULL);
  GtkWidget *grid = gtk_grid_view_new (GTK_SELECTION_MODEL (*selection), factory);
  gtk_grid_view_set_max_columns (GTK_GRID_VIEW (grid), 8);
  GtkWidget *scroll = gtk_scrolled_window_new ();
  gtk_scrolled_window_set_policy (GTK_SCROLLED_WINDOW (scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
  gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (scroll), grid);
  gtk_widget_set_vexpand (scroll, TRUE);
  gtk_widget_set_size_request (scroll, -1, 100);
  return scroll;
}

static void
build_profile (GtkWindow *window)
{
  AccountsDialog *view = view_of (window);
  GtkBox *page = GTK_BOX (gtk_box_new (GTK_ORIENTATION_VERTICAL, 12));
  GtkWidget *panels = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 12);
  view->skin_panels = panels;
  gtk_widget_set_name (panels, "account-skin-panels");
  view->preview = MESH_SKIN_WIDGET (mesh_skin_widget_new ());
  gtk_widget_set_size_request (GTK_WIDGET (view->preview), 210, 220);
  gtk_box_append (GTK_BOX (panels), GTK_WIDGET (view->preview));
  GtkBox *items = GTK_BOX (gtk_box_new (GTK_ORIENTATION_VERTICAL, 6));
  gtk_widget_set_hexpand (GTK_WIDGET (items), TRUE);
  text_label (items, C_ ("AccountsDialog|", "Skins"));
  gtk_box_append (items, texture_grid (mesh_skins_model_items (view->skins), &view->skin_selection));
  text_label (items, C_ ("AccountsDialog|", "Capes"));
  gtk_box_append (items, texture_grid (mesh_capes_model_items (view->capes), &view->cape_selection));
  gtk_box_append (GTK_BOX (panels), GTK_WIDGET (items));
  gtk_widget_set_vexpand (panels, TRUE);
  gtk_box_append (page, panels);

  GtkBox *models = GTK_BOX (gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 12));
  text_label (models, C_ ("AccountsDialog|", "Model"));
  view->classic = GTK_CHECK_BUTTON (gtk_check_button_new_with_label (C_ ("AccountsDialog|", "Classic")));
  view->slim = GTK_CHECK_BUTTON (gtk_check_button_new_with_label (C_ ("AccountsDialog|", "Slim")));
  gtk_check_button_set_group (view->slim, view->classic);
  gtk_check_button_set_active (view->classic, TRUE);
  gtk_box_append (models, GTK_WIDGET (view->classic));
  gtk_box_append (models, GTK_WIDGET (view->slim));
  gtk_box_append (page, GTK_WIDGET (models));
  AdwWrapBox *buttons = ADW_WRAP_BOX (adw_wrap_box_new ());
  adw_wrap_box_set_child_spacing (buttons, 12);
  adw_wrap_box_set_line_spacing (buttons, 8);
  adw_wrap_box_append (buttons, button_new (NULL, NC_ ("AccountsDialog|", "Open Skins Folder"), G_CALLBACK (open_skins), window));
  view->save_skin = button_new (NULL, NC_ ("AccountsDialog|", "Save Skin To File"), G_CALLBACK (save_skin), window);
  view->reset = button_new (NULL, NC_ ("AccountsDialog|", "Reset Changes"), G_CALLBACK (reset_skin), window);
  view->apply = button_new (NULL, NC_ ("AccountsDialog|", "Apply Changes"), G_CALLBACK (apply_skin), window);
  gtk_widget_add_css_class (view->apply, "suggested-action");
  adw_wrap_box_append (buttons, view->save_skin);
  adw_wrap_box_append (buttons, view->reset);
  adw_wrap_box_append (buttons, view->apply);
  gtk_box_append (page, GTK_WIDGET (buttons));
  GtkWidget *scroll = gtk_scrolled_window_new ();
  gtk_scrolled_window_set_policy (GTK_SCROLLED_WINDOW (scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
  gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (scroll), GTK_WIDGET (page));
  gtk_stack_add_named (view->pages, scroll, "profile");
  g_signal_connect_object (view->skin_selection, "notify::selected-item", G_CALLBACK (skin_selected), window, 0);
  g_signal_connect_object (view->cape_selection, "notify::selected-item", G_CALLBACK (cape_selected), window, 0);
  g_signal_connect_object (view->classic, "toggled", G_CALLBACK (model_toggled), window, 0);
  g_signal_connect_object (view->slim, "toggled", G_CALLBACK (model_toggled), window, 0);
}

static void
build_login (GtkWindow *window)
{
  AccountsDialog *view = view_of (window);
  GtkBox *page = GTK_BOX (gtk_box_new (GTK_ORIENTATION_VERTICAL, 12));
  gtk_widget_set_valign (GTK_WIDGET (page), GTK_ALIGN_CENTER);
  view->login_status = text_label (page, NULL);
  gtk_label_set_xalign (view->login_status, 0.5f);
  gtk_label_set_justify (view->login_status, GTK_JUSTIFY_CENTER);
  view->verification_code = text_label (page, NULL);
  gtk_label_set_xalign (view->verification_code, 0.5f);
  gtk_widget_set_name (GTK_WIDGET (view->verification_code), "microsoft-verification-code");
  gtk_widget_add_css_class (GTK_WIDGET (view->verification_code), "title-2");
  gtk_widget_add_css_class (GTK_WIDGET (view->verification_code), "monospace");
  view->qr = GTK_PICTURE (gtk_picture_new ());
  gtk_widget_set_name (GTK_WIDGET (view->qr), "microsoft-verification-qr");
  gtk_picture_set_content_fit (view->qr, GTK_CONTENT_FIT_SCALE_DOWN);
  gtk_widget_set_halign (GTK_WIDGET (view->qr), GTK_ALIGN_CENTER);
  gtk_box_append (page, GTK_WIDGET (view->qr));
  view->verification = GTK_BUTTON (button_new (page, NC_ ("AccountsDialog|", "Open Verification Page"), G_CALLBACK (open_verification), window));
  gtk_widget_set_halign (GTK_WIDGET (view->verification), GTK_ALIGN_CENTER);
  gtk_widget_add_css_class (GTK_WIDGET (view->verification), "suggested-action");
  AdwWrapBox *commands = ADW_WRAP_BOX (adw_wrap_box_new ());
  adw_wrap_box_set_child_spacing (commands, 12);
  adw_wrap_box_set_line_spacing (commands, 8);
  view->fresh_code = button_new (NULL, NC_ ("AccountsDialog|", "Get Fresh Code"), G_CALLBACK (new_code), window);
  gtk_widget_set_sensitive (view->fresh_code, FALSE);
  view->copy_code = button_new (NULL, NC_ ("AccountsDialog|", "Copy Code"), G_CALLBACK (copy_value), window);
  view->copy_link = button_new (NULL, NC_ ("AccountsDialog|", "Copy Link"), G_CALLBACK (copy_value), window);
  adw_wrap_box_append (commands, view->copy_code);
  adw_wrap_box_append (commands, view->copy_link);
  adw_wrap_box_append (commands, view->fresh_code);
  GtkBox *footer = GTK_BOX (gtk_box_new (GTK_ORIENTATION_VERTICAL, 8));
  gtk_widget_set_margin_top (GTK_WIDGET (footer), 8);
  gtk_box_append (footer, GTK_WIDGET (commands));
  view->countdown = GTK_PROGRESS_BAR (gtk_progress_bar_new ());
  gtk_box_append (footer, GTK_WIDGET (view->countdown));
  verification_cleared (NULL, window);
  GtkWidget *scroll = gtk_scrolled_window_new ();
  gtk_scrolled_window_set_policy (GTK_SCROLLED_WINDOW (scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
  gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (scroll), GTK_WIDGET (page));
  AdwToolbarView *layout = ADW_TOOLBAR_VIEW (adw_toolbar_view_new ());
  adw_toolbar_view_set_content (layout, scroll);
  adw_toolbar_view_add_bottom_bar (layout, GTK_WIDGET (footer));
  gtk_stack_add_named (view->pages, GTK_WIDGET (layout), "login");
}

static gboolean
close_requested (GtkWindow *window, gpointer data)
{
  (void) data;
  if (mesh_gui_close_visible_dialog (window))
    return TRUE;
  AccountsDialog *view = view_of (window);
  mesh_gui_save_window_geometry (window, view->settings, "AccountsDialogGeometry", NULL);
  return FALSE;
}

GtkWindow *
mesh_accounts_dialog_new (GtkWindow *parent, MeshAccountList *accounts, MeshSkinsModel *skins, MeshCapeCache *cape_cache, MeshSettings *settings, SoupSession *session, const gchar *initial_id)
{
  GtkWindow *window = GTK_WINDOW (adw_window_new ());
  gtk_window_set_title (window, C_ ("AccountsDialog|", "Minecraft Accounts"));
  gtk_window_set_default_size (window, 850, 600);
  gtk_window_set_transient_for (window, parent);
  gtk_window_set_destroy_with_parent (window, TRUE);

  AccountsDialog *view = g_new0 (AccountsDialog, 1);
  view->accounts = g_object_ref (accounts);
  view->skins = g_object_ref (skins);
  view->cape_cache = g_object_ref (cape_cache);
  view->capes = mesh_capes_model_new (cape_cache);
  view->settings = settings ? g_object_ref (settings) : NULL;
  view->session = g_object_ref (session);
  view->initial = g_strdup (initial_id);
  g_object_set_data_full (G_OBJECT (window), "mesh-accounts-dialog", view, free_view);

  GtkWidget *toolbar = adw_toolbar_view_new ();
  AdwHeaderBar *titlebar = ADW_HEADER_BAR (adw_header_bar_new ());
  adw_toolbar_view_add_top_bar (ADW_TOOLBAR_VIEW (toolbar), GTK_WIDGET (titlebar));
  view->account_menu = account_menu_new (window);
  adw_header_bar_pack_end (titlebar, view->account_menu);
  view->split = ADW_NAVIGATION_SPLIT_VIEW (adw_navigation_split_view_new ());
  adw_navigation_split_view_set_sidebar_width_unit (view->split, ADW_LENGTH_UNIT_PX);
  adw_navigation_split_view_set_min_sidebar_width (view->split, 230);
  adw_navigation_split_view_set_sidebar_width_fraction (view->split, 0.30);
  gdouble sidebar_width = 265;
  if (settings && mesh_settings_contains (settings, "AccountsDialogSplitterState"))
    {
      g_autoptr (GVariant) stored = mesh_settings_get (settings, "AccountsDialogSplitterState");
      if (stored && g_variant_is_of_type (stored, G_VARIANT_TYPE_STRING))
        {
          gint64 saved = 0;
          if (g_ascii_string_to_signed (g_variant_get_string (stored, NULL), 10, 100, 600, &saved, NULL))
            sidebar_width = CLAMP (saved, 240, 280);
        }
    }
  adw_navigation_split_view_set_max_sidebar_width (view->split, sidebar_width);
  GtkWidget *sidebar_layout = adw_toolbar_view_new ();
  adw_toolbar_view_add_top_bar (ADW_TOOLBAR_VIEW (sidebar_layout), adw_header_bar_new ());
  GtkWidget *sidebar = gtk_scrolled_window_new ();
  gtk_scrolled_window_set_policy (GTK_SCROLLED_WINDOW (sidebar), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
  view->list = GTK_LIST_BOX (gtk_list_box_new ());
  gtk_widget_set_name (GTK_WIDGET (view->list), "accounts-list");
  gtk_widget_add_css_class (GTK_WIDGET (view->list), "navigation-sidebar");
  gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (sidebar), GTK_WIDGET (view->list));
  adw_toolbar_view_set_content (ADW_TOOLBAR_VIEW (sidebar_layout), sidebar);
  adw_navigation_split_view_set_sidebar (view->split, adw_navigation_page_new (sidebar_layout, gtk_window_get_title (window)));
  GtkBox *content = GTK_BOX (gtk_box_new (GTK_ORIENTATION_VERTICAL, 12));
  gtk_widget_set_margin_start (GTK_WIDGET (content), 12);
  gtk_widget_set_margin_end (GTK_WIDGET (content), 12);
  gtk_widget_set_margin_top (GTK_WIDGET (content), 12);
  gtk_widget_set_margin_bottom (GTK_WIDGET (content), 12);
  adw_toolbar_view_set_content (ADW_TOOLBAR_VIEW (toolbar), GTK_WIDGET (content));
  view->detail = adw_navigation_page_new (toolbar, "");
  adw_navigation_split_view_set_content (view->split, view->detail);
  adw_navigation_split_view_set_show_content (view->split, TRUE);
  adw_window_set_content (ADW_WINDOW (window), GTK_WIDGET (view->split));

  GtkBox *header = GTK_BOX (gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 12));
  view->account_header = GTK_WIDGET (header);
  view->face = GTK_PICTURE (gtk_picture_new ());
  gtk_widget_set_size_request (GTK_WIDGET (view->face), 48, 48);
  gtk_box_append (header, GTK_WIDGET (view->face));
  view->account_name = text_label (header, NULL);
  gtk_widget_set_hexpand (GTK_WIDGET (view->account_name), TRUE);
  gtk_widget_add_css_class (GTK_WIDGET (view->account_name), "title-3");
  gtk_box_append (content, GTK_WIDGET (header));
  view->pages = GTK_STACK (gtk_stack_new ());
  gtk_stack_set_hhomogeneous (view->pages, FALSE);
  gtk_stack_set_vhomogeneous (view->pages, FALSE);
  gtk_widget_set_vexpand (GTK_WIDGET (view->pages), TRUE);
  gtk_box_append (content, GTK_WIDGET (view->pages));
  build_login (window);
  build_profile (window);
  AdwBreakpoint *compact = adw_breakpoint_new (adw_breakpoint_condition_parse ("max-width: 650sp or max-width: 650px"));
  adw_breakpoint_add_setters (compact,
                              G_OBJECT (view->split), "collapsed", TRUE,
                              G_OBJECT (content), "margin-start", 6,
                              G_OBJECT (content), "margin-end", 6,
                              G_OBJECT (view->skin_panels), "orientation", GTK_ORIENTATION_VERTICAL,
                              NULL);
  adw_window_add_breakpoint (ADW_WINDOW (window), compact);
  gtk_widget_set_size_request (GTK_WIDGET (window), 400, 360);

  GtkBox *setup = GTK_BOX (gtk_box_new (GTK_ORIENTATION_VERTICAL, 8));
  text_label (setup, C_ ("AccountsDialog|", "You just need to take one more step to be able to play Minecraft on this account."));
  view->profile_name = GTK_ENTRY (gtk_entry_new ());
  gtk_entry_set_max_length (view->profile_name, 16);
  gtk_box_append (setup, GTK_WIDGET (view->profile_name));
  view->name_status = text_label (setup, "");
  gtk_widget_add_css_class (GTK_WIDGET (view->name_status), "error");
  view->create = button_new (setup, NC_ ("AccountsDialog|", "Create Profile"), G_CALLBACK (create_profile), window);
  name_state (view, FALSE, NULL);
  g_signal_connect_object (view->profile_name, "changed", G_CALLBACK (profile_entry_changed), window, 0);
  gtk_stack_add_named (view->pages, GTK_WIDGET (setup), "setup");

  GtkBox *expired = GTK_BOX (gtk_box_new (GTK_ORIENTATION_VERTICAL, 8));
  text_label (expired, C_ ("AccountsDialog|", "This account's authentication tokens have expired and it needs to be signed in into again."));
  button_new (expired, NC_ ("AccountsDialog|", "Remove and Sign In Again"), G_CALLBACK (sign_in_again), window);
  gtk_stack_add_named (view->pages, GTK_WIDGET (expired), "expired");
  GtkBox *demo = GTK_BOX (gtk_box_new (GTK_ORIENTATION_VERTICAL, 8));
  text_label (demo, C_ ("AccountsDialog|", "This account doesn't own Minecraft yet. Without purchasing the game, you can only play the demo."));
  button_new (demo, NC_ ("AccountsDialog|", "Get Minecraft"), G_CALLBACK (get_minecraft), window);
  gtk_stack_add_named (view->pages, GTK_WIDGET (demo), "demo");

  g_signal_connect_object (view->list, "row-selected", G_CALLBACK (account_selected), window, 0);
  g_signal_connect_object (view->list, "row-activated", G_CALLBACK (account_activated), window, 0);
  g_signal_connect_object (mesh_account_list_model (accounts), "items-changed", G_CALLBACK (accounts_changed), window, 0);
  g_signal_connect_object (cape_cache, "cape-ready", G_CALLBACK (cape_ready), window, 0);
  g_signal_connect (window, "close-request", G_CALLBACK (close_requested), NULL);
  reload_accounts (window);
  mesh_gui_restore_window_geometry (window, settings, "AccountsDialogGeometry");
  return window;
}
