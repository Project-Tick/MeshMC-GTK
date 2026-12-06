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

#include "mesh-datapack-folder-model.h"
#include "mesh-desktop-services.h"
#include "mesh-dialogs.h"
#include "mesh-mcedit-tool.h"
#include "mesh-quick-play-target.h"
#include "mesh-settings-page.h"
#include "mesh-ui.h"
#include "mesh-version-filter-data.h"

typedef struct
{
  MeshInstance *instance;
  MeshWorldList *worlds;
  MeshMetaIndex *metadata;
  MeshHttpCache *cache;
#ifdef MESH_MINECRAFT_HTTP
  SoupSession *session;
#endif
  GtkWidget *toolbar, *join, *join_offline;
  GtkColumnView *table;
  GtkSingleSelection *selection;
  GSimpleActionGroup *actions;
  GtkPopover *menu;
  void (*launch) (MeshInstance *, gboolean, MeshQuickPlayTarget *, gpointer);
  gpointer launch_data;
  gboolean watching;
} WorldPage;

typedef struct
{
  GtkWidget *page;
  MeshWorld *world;
  const gchar *action;
} WorldRequest;

static WorldPage *
view_for (GtkWidget *page)
{
  return g_object_get_data (G_OBJECT (page), "mesh-world-page");
}

static void
free_view (gpointer data)
{
  WorldPage *view = data;
  if (view->watching)
    mesh_world_list_set_watching (view->worlds, FALSE, NULL);
  g_object_unref (view->instance);
  g_object_unref (view->worlds);
  g_object_unref (view->selection);
  g_object_unref (view->actions);
  g_clear_object (&view->metadata);
  g_clear_object (&view->cache);
#ifdef MESH_MINECRAFT_HTTP
  g_clear_object (&view->session);
#endif
  g_free (view);
}

static void
request_free (WorldRequest *request)
{
  g_object_unref (request->page);
  g_object_unref (request->world);
  g_free (request);
}

static GtkWindow *
parent_window (GtkWidget *page)
{
  GtkRoot *root = gtk_widget_get_root (page);
  return GTK_IS_WINDOW (root) ? GTK_WINDOW (root) : NULL;
}

static void
show_error (GtkWidget *page, const GError *error)
{
  if (error && gtk_widget_get_root (page))
    mesh_custom_message_box_show (page, _ ("Error"), error->message);
}

static gint
position_of (WorldPage *view, MeshWorld *match)
{
  GListModel *model = mesh_world_list_model (view->worlds);
  for (guint i = 0; i < g_list_model_get_n_items (model); ++i)
    {
      g_autoptr (MeshWorld) world = g_list_model_get_item (model, i);
      if (g_strcmp0 (mesh_world_path (world), mesh_world_path (match)) == 0)
        return i;
    }
  return -1;
}

static gboolean
supports_join (WorldPage *view)
{
  if (!MESH_IS_MINECRAFT_INSTANCE (view->instance) || !view->launch)
    return FALSE;
  MeshPackProfile *profile = mesh_minecraft_instance_profile (MESH_MINECRAFT_INSTANCE (view->instance));
  g_autoptr (MeshComponent) component = mesh_pack_profile_lookup (profile, "net.minecraft");
  MeshVersionFile *patch = component ? mesh_component_patch (component) : NULL;
  g_autoptr (GDateTime) release = patch ? mesh_version_file_time (patch, "releaseTime") : NULL;
  g_autoptr (GDateTime) threshold = mesh_minecraft_version_date (MESH_MINECRAFT_QUICK_PLAY);
  return release && g_date_time_compare (release, threshold) >= 0;
}

static void
enable (WorldPage *view, const gchar *name, gboolean state)
{
  GAction *action = g_action_map_lookup_action (G_ACTION_MAP (view->actions), name);
  g_simple_action_set_enabled (G_SIMPLE_ACTION (action), state);
}

static void
selection_changed (GtkSingleSelection *selection, GParamSpec *property, GtkWidget *page)
{
  (void) property;
  WorldPage *view = view_for (page);
  MeshWorld *world = gtk_single_selection_get_selected_item (selection);
  gboolean join = supports_join (view);
  gtk_widget_set_visible (view->join, join);
  gtk_widget_set_visible (view->join_offline, join);
  enable (view, "join", world && join);
  enable (view, "join-offline", world && join);
  const gchar *const requires_world[] = { "remove", "copy", "rename", "seed", "edit", "datapacks", NULL };
  for (guint i = 0; requires_world[i]; ++i)
    enable (view, requires_world[i], world != NULL);
  const gchar *icon = world ? mesh_world_icon (world) : NULL;
  enable (view, "reset", icon && *icon);
}

static void
reload (GtkWidget *page)
{
  WorldPage *view = view_for (page);
  MeshWorld *selected = gtk_single_selection_get_selected_item (view->selection);
  g_autofree gchar *path = selected ? g_strdup (mesh_world_path (selected)) : NULL;
  g_autoptr (GError) error = NULL;
  if (!mesh_world_list_reload (view->worlds, &error))
    {
      show_error (page, error);
      return;
    }
  GListModel *items = G_LIST_MODEL (view->selection);
  for (guint i = 0; path && i < g_list_model_get_n_items (items); ++i)
    {
      g_autoptr (MeshWorld) world = g_list_model_get_item (items, i);
      if (g_strcmp0 (mesh_world_path (world), path) == 0)
        {
          gtk_single_selection_set_selected (view->selection, i);
          break;
        }
    }
}

static void
view_action (GSimpleAction *action, GVariant *parameter, gpointer data)
{
  (void) parameter;
  GtkWidget *page = data;
  WorldPage *view = view_for (page);
  if (g_str_equal (g_action_get_name (G_ACTION (action)), "refresh"))
    reload (page);
  else
    {
      g_autoptr (GError) error = NULL;
      if (!mesh_desktop_open_directory (mesh_world_list_directory (view->worlds), &error))
        show_error (page, error);
    }
}

static void
opened (GtkWidget *page)
{
  WorldPage *view = view_for (page);
  g_autoptr (GError) error = NULL;
  view->watching = mesh_world_list_set_watching (view->worlds, TRUE, &error);
  show_error (page, error);
  selection_changed (view->selection, NULL, page);
}

static void
closed (GtkWidget *page)
{
  WorldPage *view = view_for (page);
  if (view->watching)
    mesh_world_list_set_watching (view->worlds, FALSE, NULL);
  view->watching = FALSE;
  if (view->menu)
    gtk_popover_popdown (view->menu);
}

static void
files_picked (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (GtkWidget) page = data;
  g_autoptr (GListModel) files = gtk_file_dialog_open_multiple_finish (GTK_FILE_DIALOG (source), result, NULL);
  if (!files || !gtk_widget_get_root (page))
    return;
  WorldPage *view = view_for (page);
  for (guint i = 0; i < g_list_model_get_n_items (files); ++i)
    {
      g_autoptr (GFile) file = g_list_model_get_item (files, i);
      g_autofree gchar *path = g_file_get_path (file);
      g_autoptr (GError) error = NULL;
      g_autoptr (MeshWorld) world = path ? mesh_world_list_install (view->worlds, path, NULL, &error) : NULL;
      show_error (page, error);
    }
}

static void
add_action (GSimpleAction *action, GVariant *parameter, gpointer data)
{
  (void) action;
  (void) parameter;
  GtkWidget *page = data;
  g_autoptr (GtkFileDialog) picker = gtk_file_dialog_new ();
  gtk_file_dialog_set_title (picker, C_ ("WorldListPage|", "Select a Minecraft world zip"));
  g_autoptr (GtkFileFilter) filter = gtk_file_filter_new ();
  gtk_file_filter_set_name (filter, C_ ("WorldListPage|", "Minecraft World Zip File (*.zip)"));
  gtk_file_filter_add_suffix (filter, "zip");
  g_autoptr (GListStore) filters = g_list_store_new (GTK_TYPE_FILE_FILTER);
  g_list_store_append (filters, filter);
  gtk_file_dialog_set_filters (picker, G_LIST_MODEL (filters));
  gtk_file_dialog_set_default_filter (picker, filter);
  gtk_file_dialog_open_multiple (picker, parent_window (page), NULL, files_picked, g_object_ref (page));
}

static gboolean
drop_worlds (GtkDropTarget *target, const GValue *value, gdouble x, gdouble y, GtkWidget *page)
{
  (void) target;
  (void) x;
  (void) y;
  g_autoptr (GError) error = NULL;
  GdkFileList *files = g_value_get_boxed (value);
  gboolean ok = mesh_world_list_import_files (view_for (page)->worlds, gdk_file_list_get_files (files), &error);
  show_error (page, error);
  return ok;
}

static GdkContentProvider *
drag_world (GtkDragSource *source, gdouble x, gdouble y, GtkWidget *page)
{
  (void) source;
  (void) x;
  (void) y;
  MeshWorld *world = gtk_single_selection_get_selected_item (view_for (page)->selection);
  if (!world)
    return NULL;
  g_autoptr (GFile) file = g_file_new_for_path (mesh_world_path (world));
  GdkFileList *files = gdk_file_list_new_from_array (&file, 1);
  GdkContentProvider *provider = gdk_content_provider_new_typed (GDK_TYPE_FILE_LIST, files);
  g_boxed_free (GDK_TYPE_FILE_LIST, files);
  return provider;
}

static void
delete_answered (GObject *source, GAsyncResult *result, gpointer data)
{
  WorldRequest *request = data;
  if (g_strcmp0 (adw_alert_dialog_choose_finish (ADW_ALERT_DIALOG (source), result), "delete") == 0)
    {
      WorldPage *view = view_for (request->page);
      gint position = position_of (view, request->world);
      g_autoptr (GError) error = NULL;
      if (position >= 0 && !mesh_world_list_delete (view->worlds, position, 1, &error))
        show_error (request->page, error);
    }
  request_free (request);
}

static void
name_answered (GObject *source, GAsyncResult *result, gpointer data)
{
  WorldRequest *request = data;
  GtkWidget *page = request->page;
  WorldPage *view = view_for (page);
  AdwAlertDialog *dialog = ADW_ALERT_DIALOG (source);
  const gchar *response = adw_alert_dialog_choose_finish (dialog, result);
  GtkEditable *field = GTK_EDITABLE (adw_alert_dialog_get_extra_child (dialog));
  const gchar *name = gtk_editable_get_text (field);
  if (g_strcmp0 (response, "ok") == 0 && *name && position_of (view, request->world) >= 0)
    {
      g_autoptr (GError) error = NULL;
      if (g_str_equal (request->action, "copy"))
        {
          g_autoptr (MeshWorld) copy = mesh_world_install (request->world, mesh_world_list_directory (view->worlds), name, &error);
        }
      else
        mesh_world_rename (request->world, name, &error);
      show_error (page, error);
      reload (page);
    }
  request_free (request);
}

static void
perform_world_action (WorldRequest *request)
{
  GtkWidget *page = request->page;
  WorldPage *view = view_for (page);
  const gchar *action = request->action;
  gboolean copy = g_str_equal (action, "copy");
  if (copy || g_str_equal (action, "rename"))
    {
      const gchar *title = copy ? _ ("Copy World") : _ ("Rename World");
      const gchar *message = copy ? C_ ("WorldListPage|", "Enter a new name for the copy.") : C_ ("WorldListPage|", "Enter a new world name.");
      AdwAlertDialog *dialog = ADW_ALERT_DIALOG (adw_alert_dialog_new (title, message));
      GtkWidget *entry = gtk_entry_new ();
      gtk_editable_set_text (GTK_EDITABLE (entry), mesh_world_name (request->world));
      gtk_entry_set_activates_default (GTK_ENTRY (entry), TRUE);
      gtk_accessible_update_property (GTK_ACCESSIBLE (entry), GTK_ACCESSIBLE_PROPERTY_LABEL, _ ("World Name"), -1);
      adw_alert_dialog_set_extra_child (dialog, entry);
      adw_dialog_set_focus (ADW_DIALOG (dialog), entry);
      adw_alert_dialog_add_responses (dialog, "cancel", _ ("Cancel"), "ok", copy ? _ ("Copy") : _ ("Rename"), NULL);
      adw_alert_dialog_set_close_response (dialog, "cancel");
      adw_alert_dialog_set_default_response (dialog, "ok");
      adw_alert_dialog_set_response_appearance (dialog, "ok", ADW_RESPONSE_SUGGESTED);
      adw_alert_dialog_choose (dialog, page, NULL, name_answered, request);
      return;
    }
  if (g_str_equal (action, "edit"))
    {
      MeshSettings *settings = page_settings (page);
      g_autofree gchar *path = setting_string (settings, "MCEditPath");
      g_autoptr (GError) error = NULL;
      if (!mesh_mcedit_check (path, NULL))
        mesh_custom_message_box_show (page, C_ ("WorldListPage|", "No MCEdit found or set up!"),
                                      C_ ("WorldListPage|", "You do not have MCEdit set up or it was moved.\nYou can set it up in the global settings."));
      else if (!mesh_mcedit_open_world (settings, mesh_world_path (request->world), &error))
        mesh_custom_message_box_show (page, C_ ("WorldListPage|", "MCEdit failed to start!"), error->message);
    }
  else
    {
      g_autofree gchar *path = g_build_filename (mesh_world_path (request->world), "datapacks", NULL);
      if (!MESH_IS_MINECRAFT_INSTANCE (view->instance))
        mesh_desktop_open_directory (path, NULL);
      else
        {
          g_autoptr (MeshModFolder) folder = mesh_datapack_folder_new (path);
          g_autofree gchar *title = mesh_format (C_ ("WorldListPage|", "Data packs for %1"), (const gchar *[]){ mesh_world_name (request->world), NULL });
#ifdef MESH_MINECRAFT_HTTP
          SoupSession *session = view->session;
#else
          SoupSession *session = NULL;
#endif
          MeshPageSpec spec = mesh_data_pack_page_new (MESH_MINECRAFT_INSTANCE (view->instance), folder,
                                                       page_settings (page), view->metadata, session, view->cache);
          GtkWindow *parent = parent_window (page);
          GtkWindow *dialog = mesh_page_dialog_new_full (parent, title, page_settings (page), &spec, 1,
                                                         "datapacks", "DataPackManagerGeometry");
          gtk_window_set_modal (dialog, TRUE);
          mesh_page_container_set_sidebar_visible (mesh_page_dialog_container (dialog), FALSE);
          gtk_window_present (dialog);
        }
    }
  request_free (request);
}

static void
safety_answered (GObject *source, GAsyncResult *result, gpointer data)
{
  WorldRequest *request = data;
  if (g_strcmp0 (adw_alert_dialog_choose_finish (ADW_ALERT_DIALOG (source), result), "yes") == 0 &&
      gtk_widget_get_root (request->page))
    perform_world_action (request);
  else
    request_free (request);
}

static void
world_action (GSimpleAction *action, GVariant *parameter, gpointer data)
{
  (void) parameter;
  GtkWidget *page = data;
  WorldPage *view = view_for (page);
  MeshWorld *world = gtk_single_selection_get_selected_item (view->selection);
  if (!world)
    return;
  const gchar *name = g_action_get_name (G_ACTION (action));
  if (g_str_equal (name, "seed"))
    {
      g_autofree gchar *seed = g_strdup_printf ("%" G_GINT64_FORMAT, mesh_world_seed (world));
      mesh_gui_copy_text (page, seed);
      return;
    }
  if (g_str_equal (name, "join") || g_str_equal (name, "join-offline"))
    {
      g_autoptr (MeshQuickPlayTarget) target = mesh_quick_play_singleplayer (mesh_world_folder (world));
      view->launch (view->instance, g_str_equal (name, "join"), target, view->launch_data);
      return;
    }
  if (g_str_equal (name, "reset"))
    {
      gint position = position_of (view, world);
      g_autoptr (GError) error = NULL;
      if (position >= 0 && !mesh_world_list_reset_icon (view->worlds, position, &error))
        show_error (page, error);
      selection_changed (view->selection, NULL, page);
      return;
    }
  WorldRequest *request = g_new0 (WorldRequest, 1);
  request->page = g_object_ref (page);
  request->world = g_object_ref (world);
  request->action = name;
  if (g_str_equal (name, "remove"))
    {
      g_autofree gchar *message = g_strdup_printf (_ ("“%s” and its saved progress will be permanently deleted."), mesh_world_name (world));
      AdwAlertDialog *dialog = ADW_ALERT_DIALOG (adw_alert_dialog_new (_ ("Delete World?"), message));
      adw_alert_dialog_add_responses (dialog, "cancel", _ ("Cancel"), "delete", _ ("Delete"), NULL);
      adw_alert_dialog_set_close_response (dialog, "cancel");
      adw_alert_dialog_set_default_response (dialog, "cancel");
      adw_alert_dialog_set_response_appearance (dialog, "delete", ADW_RESPONSE_DESTRUCTIVE);
      adw_alert_dialog_choose (dialog, page, NULL, delete_answered, request);
    }
  else if (mesh_instance_is_running (view->instance))
    {
      AdwAlertDialog *dialog = ADW_ALERT_DIALOG (adw_alert_dialog_new (_ ("Minecraft Is Running"),
                                                                       _ ("Working with a world while Minecraft is running can cause data loss.")));
      adw_alert_dialog_add_responses (dialog, "cancel", _ ("Cancel"), "yes", _ ("Continue Anyway"), NULL);
      adw_alert_dialog_set_close_response (dialog, "cancel");
      adw_alert_dialog_set_default_response (dialog, "cancel");
      adw_alert_dialog_choose (dialog, page, NULL, safety_answered, request);
    }
  else
    perform_world_action (request);
}

enum
{
  WORLD_NAME,
  WORLD_MODE,
  WORLD_DAYS,
  WORLD_LAST,
  WORLD_FOLDER
};

static gchar *
display_field (MeshWorld *world, guint field)
{
  switch (field)
    {
    case WORLD_NAME:
      return g_strdup (mesh_world_name (world));
    case WORLD_MODE:
      return mesh_world_game_mode_label (world);
    case WORLD_DAYS:
      {
        gint64 days;
        return mesh_world_day_count (world, &days) ? g_strdup_printf ("%" G_GINT64_FORMAT, days) : g_strdup ("");
      }
    case WORLD_LAST:
      {
        GDateTime *last = mesh_world_last_played (world);
        g_autoptr (GDateTime) local = last ? g_date_time_to_local (last) : NULL;
        return local ? g_date_time_format (local, "%x %X") : g_strdup ("");
      }
    default:
      return g_strdup (mesh_world_folder (world));
    }
}

static gint
compare (gconstpointer a, gconstpointer b, gpointer data)
{
  guint field = GPOINTER_TO_UINT (data);
  MeshWorld *left = (MeshWorld *) a, *right = (MeshWorld *) b;
  if (field == WORLD_LAST)
    {
      GDateTime *l = mesh_world_last_played (left), *r = mesh_world_last_played (right);
      return l && r ? g_date_time_compare (l, r) : l ? 1
                                               : r   ? -1
                                                     : 0;
    }
  if (field == WORLD_DAYS)
    {
      gint64 l = -1, r = -1;
      mesh_world_day_count (left, &l);
      mesh_world_day_count (right, &r);
      return (l > r) - (l < r);
    }
  g_autofree gchar *l = display_field (left, field);
  g_autofree gchar *r = display_field (right, field);
  g_autofree gchar *left_lower = g_utf8_casefold (l ? l : "", -1);
  g_autofree gchar *right_lower = g_utf8_casefold (r ? r : "", -1);
  return g_utf8_collate (left_lower, right_lower);
}

static void
setup_cell (GtkSignalListItemFactory *factory, GtkListItem *item, gpointer data)
{
  (void) factory;
  guint field = GPOINTER_TO_UINT (data);
  GtkWidget *label = gtk_label_new (NULL);
  gtk_label_set_xalign (GTK_LABEL (label), 0);
  gtk_label_set_ellipsize (GTK_LABEL (label), PANGO_ELLIPSIZE_END);
  GtkWidget *cell = label;
  if (field == WORLD_NAME)
    {
      cell = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 8);
      GtkWidget *image = gtk_image_new ();
      gtk_image_set_pixel_size (GTK_IMAGE (image), 48);
      gtk_box_append (GTK_BOX (cell), image);
      gtk_box_append (GTK_BOX (cell), label);
    }
  g_object_set_data (G_OBJECT (cell), "mesh-world-cell", item);
  gtk_list_item_set_child (item, cell);
}

static void
bind_cell (GtkSignalListItemFactory *factory, GtkListItem *item, gpointer data)
{
  (void) factory;
  guint field = GPOINTER_TO_UINT (data);
  MeshWorld *world = gtk_list_item_get_item (item);
  GtkWidget *cell = gtk_list_item_get_child (item);
  GtkLabel *label = GTK_LABEL (field == WORLD_NAME ? gtk_widget_get_last_child (cell) : cell);
  g_autofree gchar *text = display_field (world, field);
  gtk_label_set_text (label, text ? text : "");
  if (field == WORLD_NAME)
    {
      GtkImage *image = GTK_IMAGE (gtk_widget_get_first_child (cell));
      const gchar *icon = mesh_world_icon (world);
      if (icon && *icon)
        gtk_image_set_from_file (image, icon);
      else
        gtk_image_set_from_icon_name (image, "folder-symbolic");
    }
}

static void
add_column (WorldPage *view, guint field, const gchar *title)
{
  GtkListItemFactory *factory = gtk_signal_list_item_factory_new ();
  g_signal_connect (factory, "setup", G_CALLBACK (setup_cell), GUINT_TO_POINTER (field));
  g_signal_connect (factory, "bind", G_CALLBACK (bind_cell), GUINT_TO_POINTER (field));
  g_autoptr (GtkColumnViewColumn) column = gtk_column_view_column_new (title, factory);
  g_autoptr (GtkSorter) sorter = GTK_SORTER (gtk_custom_sorter_new (compare, GUINT_TO_POINTER (field), NULL));
  gtk_column_view_column_set_sorter (column, sorter);
  gtk_column_view_column_set_resizable (column, TRUE);
  gtk_column_view_column_set_expand (column, field == WORLD_NAME);
  gtk_column_view_append_column (view->table, column);
  if (field == WORLD_NAME)
    gtk_column_view_sort_by_column (view->table, column, GTK_SORT_ASCENDING);
}

static void
menu_closed (GtkPopover *menu, GtkWidget *page)
{
  view_for (page)->menu = NULL;
  mesh_gui_remove_closed_popover (menu);
}

static void
context_menu (GtkGestureClick *gesture, gint count, gdouble x, gdouble y, GtkWidget *page)
{
  (void) gesture;
  (void) count;
  WorldPage *view = view_for (page);
  if (view->menu)
    return;
  GtkWidget *table = GTK_WIDGET (view->table);
  for (GtkWidget *picked = gtk_widget_pick (table, x, y, GTK_PICK_DEFAULT);
       picked && picked != table; picked = gtk_widget_get_parent (picked))
    {
      GtkListItem *item = g_object_get_data (G_OBJECT (picked), "mesh-world-cell");
      if (item)
        {
          gtk_single_selection_set_selected (view->selection, gtk_list_item_get_position (item));
          break;
        }
    }
  g_autoptr (GMenuModel) model = mesh_action_bar_create_context_menu (view->toolbar);
  view->menu = GTK_POPOVER (gtk_popover_menu_new_from_model (model));
  gtk_widget_set_parent (GTK_WIDGET (view->menu), table);
  const GdkRectangle point = { (gint) x, (gint) y, 1, 1 };
  gtk_popover_set_pointing_to (view->menu, &point);
  g_signal_connect_object (view->menu, "closed", G_CALLBACK (menu_closed), page, 0);
  gtk_popover_popup (view->menu);
}

static gboolean
keyboard (GtkEventControllerKey *keys, guint key, guint code, GdkModifierType mods, GtkWidget *page)
{
  (void) keys;
  (void) code;
  (void) mods;
  return key == GDK_KEY_Delete && gtk_widget_activate_action (page, "worlds.remove", NULL);
}

static GtkWidget *
tool (WorldPage *view, const gchar *label, const gchar *name, const gchar *icon)
{
  g_autofree gchar *action = g_strconcat ("worlds.", name, NULL);
  GtkWidget *button = mesh_action_bar_add_action (view->toolbar, g_dpgettext2 (GETTEXT_PACKAGE, "WorldListPage|", label), icon, NULL, action, FALSE, NULL);
  gtk_widget_set_hexpand (button, FALSE);
  return button;
}

MeshPageSpec
mesh_world_list_page_new (MeshInstance *instance, MeshWorldList *worlds, MeshSettings *settings, MeshMetaIndex *metadata, SoupSession *session, MeshHttpCache *cache, void (*launch) (MeshInstance *, gboolean, MeshQuickPlayTarget *, gpointer), gpointer data)
{
  GtkWidget *page = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 8);
  GtkWidget *scroll = gtk_scrolled_window_new ();
  WorldPage *view = g_new0 (WorldPage, 1);
  view->instance = g_object_ref (instance);
  view->worlds = g_object_ref (worlds);
  view->metadata = metadata ? g_object_ref (metadata) : NULL;
  view->cache = cache ? g_object_ref (cache) : NULL;
#ifdef MESH_MINECRAFT_HTTP
  view->session = session ? g_object_ref (session) : NULL;
#else
  (void) session;
#endif
  view->launch = launch;
  view->launch_data = data;
  page_set_settings (page, settings);
  g_object_set_data_full (G_OBJECT (page), "mesh-world-page", view, free_view);
  view->actions = g_simple_action_group_new ();
  const GActionEntry entries[] = {
    { .name = "add", .activate = add_action },
    { .name = "refresh", .activate = view_action },
    { .name = "folder", .activate = view_action },
    { .name = "join", .activate = world_action },
    { .name = "join-offline", .activate = world_action },
    { .name = "copy", .activate = world_action },
    { .name = "rename", .activate = world_action },
    { .name = "remove", .activate = world_action },
    { .name = "edit", .activate = world_action },
    { .name = "seed", .activate = world_action },
    { .name = "datapacks", .activate = world_action },
    { .name = "reset", .activate = world_action },
  };
  g_action_map_add_action_entries (G_ACTION_MAP (view->actions), entries, G_N_ELEMENTS (entries), page);
  gtk_widget_insert_action_group (page, "worlds", G_ACTION_GROUP (view->actions));

  view->toolbar = mesh_action_bar_new (GTK_BOX (page), scroll, "worldToolBar");
  mesh_action_bar_promote (view->toolbar, tool (view, NC_ ("WorldListPage|", "Add"), "add", NULL));
  mesh_action_bar_add_separator (view->toolbar);
  view->join = tool (view, NC_ ("WorldListPage|", "Join"), "join", NULL);
  mesh_action_bar_promote (view->toolbar, view->join);
  view->join_offline = tool (view, NC_ ("WorldListPage|", "Join offline"), "join-offline", NULL);
  tool (view, NC_ ("WorldListPage|", "Rename"), "rename", NULL);
  tool (view, NC_ ("WorldListPage|", "Copy"), "copy", NULL);
  tool (view, NC_ ("WorldListPage|", "Remove"), "remove", NULL);
  tool (view, NC_ ("WorldListPage|", "MCEdit"), "edit", NULL);
  tool (view, NC_ ("WorldListPage|", "Datapacks"), "datapacks", NULL);
  tool (view, NC_ ("WorldListPage|", "Reset Icon"), "reset", NULL);
  mesh_action_bar_add_separator (view->toolbar);
  tool (view, NC_ ("WorldListPage|", "Copy Seed"), "seed", NULL);
  tool (view, NC_ ("WorldListPage|", "Refresh"), "refresh", NULL);
  tool (view, NC_ ("WorldListPage|", "View Folder"), "folder", NULL);

  view->table = GTK_COLUMN_VIEW (gtk_column_view_new (NULL));
  GtkSortListModel *sorted = gtk_sort_list_model_new (g_object_ref (mesh_world_list_model (worlds)),
                                                      g_object_ref (gtk_column_view_get_sorter (view->table)));
  view->selection = gtk_single_selection_new (G_LIST_MODEL (sorted));
  gtk_single_selection_set_autoselect (view->selection, FALSE);
  gtk_single_selection_set_can_unselect (view->selection, TRUE);
  gtk_single_selection_set_selected (view->selection, GTK_INVALID_LIST_POSITION);
  gtk_column_view_set_model (view->table, GTK_SELECTION_MODEL (view->selection));
  const gchar *columns[] = { "Name", "Game Mode", "Days", "Last Played", "Folder" };
  for (guint i = 0; i < G_N_ELEMENTS (columns); ++i)
    add_column (view, i, g_dpgettext2 (GETTEXT_PACKAGE, "WorldList|", columns[i]));
  gtk_widget_set_vexpand (scroll, TRUE);
  gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (scroll), GTK_WIDGET (view->table));
  g_signal_connect_object (view->selection, "notify::selected-item", G_CALLBACK (selection_changed), page, 0);

  GtkDropTarget *drop = gtk_drop_target_new (GDK_TYPE_FILE_LIST, GDK_ACTION_COPY);
  g_signal_connect_object (drop, "drop", G_CALLBACK (drop_worlds), page, 0);
  gtk_widget_add_controller (scroll, GTK_EVENT_CONTROLLER (drop));
  GtkDragSource *drag = gtk_drag_source_new ();
  gtk_drag_source_set_actions (drag, GDK_ACTION_COPY);
  g_signal_connect_object (drag, "prepare", G_CALLBACK (drag_world), page, 0);
  gtk_widget_add_controller (GTK_WIDGET (view->table), GTK_EVENT_CONTROLLER (drag));
  GtkGesture *click = gtk_gesture_click_new ();
  gtk_gesture_single_set_button (GTK_GESTURE_SINGLE (click), GDK_BUTTON_SECONDARY);
  g_signal_connect_object (click, "pressed", G_CALLBACK (context_menu), page, 0);
  gtk_widget_add_controller (GTK_WIDGET (view->table), GTK_EVENT_CONTROLLER (click));
  GtkEventController *keys = gtk_event_controller_key_new ();
  g_signal_connect_object (keys, "key-pressed", G_CALLBACK (keyboard), page, 0);
  gtk_widget_add_controller (GTK_WIDGET (view->table), keys);
  selection_changed (view->selection, NULL, page);
  return (MeshPageSpec){ .id = "worlds", .title = C_ ("WorldListPage|", "Worlds"), .help = "Worlds", .content = page, .opened = opened, .closed = closed };
}
