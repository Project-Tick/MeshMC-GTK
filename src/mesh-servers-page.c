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
#include "mesh-file-system.h"
#include "mesh-nbt.h"
#include "mesh-quick-play-target.h"
#include "mesh-settings-page.h"
#include "mesh-ui.h"

#define SERVERS_LIMIT (16 * 1024 * 1024)

typedef struct
{
  GObject parent;
  gchar *name, *address, *icon;
  GBytes *other;
  guint resources;
} ServerRow;

typedef GObjectClass ServerRowClass;
G_DEFINE_TYPE (ServerRow, server_row, G_TYPE_OBJECT)

static guint row_changed;

static void
row_free (GObject *object)
{
  ServerRow *row = (ServerRow *) object;
  g_free (row->name);
  g_free (row->address);
  g_free (row->icon);
  g_clear_pointer (&row->other, g_bytes_unref);
  G_OBJECT_CLASS (server_row_parent_class)->finalize (object);
}

static void
server_row_class_init (ServerRowClass *klass)
{
  klass->finalize = row_free;
  row_changed = g_signal_new ("changed", G_TYPE_FROM_CLASS (klass), G_SIGNAL_RUN_LAST, 0,
                              NULL, NULL, NULL, G_TYPE_NONE, 0);
}

static void
server_row_init (ServerRow *row)
{
  row->name = g_strdup (C_ ("ServersPage", "Minecraft Server"));
  row->address = g_strdup ("");
}

typedef struct
{
  MeshInstance *instance;
  GFile *file;
  GFileMonitor *monitor;
  GBytes *document;
  gchar *etag;
  NbtTag servers;
  GListStore *rows;
  GtkSingleSelection *selection;
  GtkEditable *name, *address;
  GtkDropDown *resources;
  GSimpleActionGroup *actions;
  GtkWidget *toolbar, *table;
  GtkPopover *popover;
  void (*launch) (MeshInstance *, gboolean, MeshQuickPlayTarget *, gpointer);
  gpointer data;
  guint timer;
  gboolean loaded, reading, dirty, opened;
} ServersPage;

static ServersPage *
view_for (GtkWidget *page)
{
  return g_object_get_data (G_OBJECT (page), "mesh-servers-page");
}

static void
free_view (gpointer data)
{
  ServersPage *view = data;
  if (view->timer)
    g_source_remove (view->timer);
  if (view->monitor)
    g_file_monitor_cancel (view->monitor);
  g_clear_object (&view->monitor);
  g_object_unref (view->file);
  g_object_unref (view->instance);
  g_object_unref (view->rows);
  g_object_unref (view->selection);
  g_object_unref (view->actions);
  g_clear_pointer (&view->document, g_bytes_unref);
  g_free (view->etag);
  g_free (view);
}

static gboolean
parse_row (NbtCursor *cursor, GListStore *rows)
{
  ServerRow *row = g_object_new (server_row_get_type (), NULL);
  g_autoptr (GObject) owner = G_OBJECT (row);
  g_autoptr (GByteArray) other = g_byte_array_new ();
  guint64 type, length;
  for (;;)
    {
      gsize begin = cursor->offset;
      if (!mesh_nbt_read_uint (cursor, 1, &type))
        return FALSE;
      if (type == NBT_END)
        break;
      const guint8 *raw_key = mesh_nbt_read_string (cursor, &length);
      if (!raw_key)
        return FALSE;
      g_autofree gchar *key = g_strndup ((const gchar *) raw_key, length);
      gchar **field = g_str_equal (key, "name") ? &row->name : g_str_equal (key, "ip") ? &row->address
                                                           : g_str_equal (key, "icon") ? &row->icon
                                                                                       : NULL;
      if (field && type == NBT_STRING)
        {
          const guint8 *raw_value = mesh_nbt_read_string (cursor, &length);
          if (!raw_value)
            return FALSE;
          g_free (*field);
          *field = mesh_nbt_decode_name (raw_value, length);
        }
      else if (g_str_equal (key, "acceptTextures") && type == NBT_BYTE)
        {
          guint64 value;
          if (!mesh_nbt_read_uint (cursor, 1, &value))
            return FALSE;
          row->resources = value ? 1 : 2;
        }
      else
        {
          if (!mesh_nbt_skip_payload (cursor, type, 0))
            return FALSE;
          if (!field && !g_str_equal (key, "acceptTextures"))
            g_byte_array_append (other, cursor->data + begin, cursor->offset - begin);
        }
    }
  row->other = g_byte_array_free_to_bytes (g_steal_pointer (&other));
  g_list_store_append (rows, row);
  return TRUE;
}

static gboolean
parse_document (GBytes *bytes, GListStore *rows, NbtTag *out)
{
  if (!bytes)
    return TRUE;
  NbtCursor cursor = mesh_nbt_cursor_for (bytes);
  NbtTag root, list;
  if (!mesh_nbt_root_compound (cursor, &root))
    return FALSE;
  if (!mesh_nbt_find_tag (cursor, &root, "servers", &list))
    {
      *out = (NbtTag){ .start = root.end - 1, .end = root.end - 1 };
      return TRUE;
    }
  if (list.type != NBT_LIST)
    return FALSE;
  cursor.offset = list.payload;
  cursor.size = list.end;
  guint64 type, count;
  if (!mesh_nbt_read_uint (&cursor, 1, &type) || !mesh_nbt_read_uint (&cursor, 4, &count) ||
      (type != NBT_COMPOUND && !(count == 0 && type == NBT_END)) || count > 100000)
    return FALSE;
  for (guint64 i = 0; i < count; ++i)
    if (!parse_row (&cursor, rows))
      return FALSE;
  *out = list;
  return cursor.offset == list.end;
}

static void
enabled (ServersPage *view, const gchar *key, gboolean enable)
{
  GAction *action = g_action_map_lookup_action (G_ACTION_MAP (view->actions), key);
  g_simple_action_set_enabled (G_SIMPLE_ACTION (action), enable);
}

static void
update_form (GtkWidget *page)
{
  ServersPage *view = view_for (page);
  ServerRow *row = gtk_single_selection_get_selected_item (view->selection);
  gboolean editable = view->loaded && !mesh_instance_is_running (view->instance);
  gboolean selected = row && editable;
  guint position = gtk_single_selection_get_selected (view->selection);
  guint count = g_list_model_get_n_items (G_LIST_MODEL (view->rows));
  enabled (view, "add", editable);
  enabled (view, "remove", selected);
  enabled (view, "up", selected && position > 0);
  enabled (view, "down", selected && position + 1 < count);
  enabled (view, "join", selected && view->launch != NULL);
  gtk_widget_set_sensitive (GTK_WIDGET (view->name), selected);
  gtk_widget_set_sensitive (GTK_WIDGET (view->address), selected);
  gtk_widget_set_sensitive (GTK_WIDGET (view->resources), selected);
  view->reading = TRUE;
  gtk_editable_set_text (view->name, row ? row->name : "");
  gtk_editable_set_text (view->address, row ? row->address : "");
  gtk_drop_down_set_selected (view->resources, row ? row->resources : 0);
  view->reading = FALSE;
}

static void
selection_changed (GtkSingleSelection *selection, GParamSpec *property, GtkWidget *page)
{
  (void) selection;
  (void) property;
  update_form (page);
}

static gboolean
load (GtkWidget *page, GError **error)
{
  ServersPage *view = view_for (page);
  if (view->dirty)
    return TRUE;
  view->loaded = FALSE;
  g_autoptr (GError) failure = NULL;
  g_autoptr (GBytes) bytes = mesh_fs_read_limited (view->file, SERVERS_LIMIT, NULL, &failure);
  if (!bytes && !g_error_matches (failure, G_IO_ERROR, G_IO_ERROR_NOT_FOUND))
    {
      g_propagate_error (error, g_steal_pointer (&failure));
      update_form (page);
      return FALSE;
    }
  g_autoptr (GListStore) rows = g_list_store_new (server_row_get_type ());
  NbtTag servers = { 0 };
  if (!parse_document (bytes, rows, &servers))
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "Invalid Minecraft servers.dat");
      update_form (page);
      return FALSE;
    }
  g_autoptr (GFileInfo) file_info = bytes ? g_file_query_info (view->file, G_FILE_ATTRIBUTE_ETAG_VALUE, G_FILE_QUERY_INFO_NOFOLLOW_SYMLINKS, NULL, NULL) : NULL;
  g_set_str (&view->etag, file_info ? g_file_info_get_etag (file_info) : NULL);
  g_clear_pointer (&view->document, g_bytes_unref);
  view->document = g_steal_pointer (&bytes);
  view->servers = servers;
  view->loaded = TRUE;
  ServerRow *selected = gtk_single_selection_get_selected_item (view->selection);
  g_autofree gchar *address = selected ? g_strdup (selected->address) : NULL;
  g_autoptr (GPtrArray) replacement = g_ptr_array_new_with_free_func (g_object_unref);
  guint found = GTK_INVALID_LIST_POSITION;
  for (guint i = 0; i < g_list_model_get_n_items (G_LIST_MODEL (rows)); ++i)
    {
      ServerRow *row = g_list_model_get_item (G_LIST_MODEL (rows), i);
      if (address && g_str_equal (address, row->address) && found == GTK_INVALID_LIST_POSITION)
        found = i;
      g_ptr_array_add (replacement, row);
    }
  g_list_store_splice (view->rows, 0, g_list_model_get_n_items (G_LIST_MODEL (view->rows)), replacement->pdata, replacement->len);
  gtk_single_selection_set_selected (view->selection, found);
  update_form (page);
  return TRUE;
}

static gboolean
save (GtkWidget *page, GError **error)
{
  ServersPage *view = view_for (page);
  if (!view->dirty)
    return TRUE;
  if (view->timer)
    g_clear_handle_id (&view->timer, g_source_remove);
  guint count = g_list_model_get_n_items (G_LIST_MODEL (view->rows));
  g_autoptr (GByteArray) output = g_byte_array_new ();
  NbtCursor old = { 0 };
  if (view->document)
    {
      old = mesh_nbt_cursor_for (view->document);
      g_byte_array_append (output, old.data, view->servers.start);
    }
  else
    {
      const guint8 root[] = { NBT_COMPOUND, 0, 0 };
      g_byte_array_append (output, root, sizeof root);
    }
  const guint8 list[] = { NBT_LIST, 0, 7, 's', 'e', 'r', 'v', 'e', 'r', 's', NBT_COMPOUND,
                          count >> 24, count >> 16, count >> 8, count };
  const guint8 end = NBT_END;
  g_byte_array_append (output, list, sizeof list);
  for (guint i = 0; i < count; ++i)
    {
      g_autoptr (GObject) object = g_list_model_get_item (G_LIST_MODEL (view->rows), i);
      ServerRow *row = (ServerRow *) object;
      g_autofree gchar *name = g_strstrip (g_strdup (row->name));
      g_autofree gchar *address = g_strstrip (g_strdup (row->address));
      if (!mesh_nbt_write_string_tag (output, "name", name, error) ||
          !mesh_nbt_write_string_tag (output, "ip", address, error) ||
          (row->icon && !mesh_nbt_write_string_tag (output, "icon", row->icon, error)))
        return FALSE;
      if (row->resources)
        {
          const guint8 resources[] = { NBT_BYTE, 0, 14, 'a', 'c', 'c', 'e', 'p', 't',
                                       'T', 'e', 'x', 't', 'u', 'r', 'e', 's', row->resources == 1 };
          g_byte_array_append (output, resources, sizeof resources);
        }
      gsize size = 0;
      const guint8 *other = row->other ? g_bytes_get_data (row->other, &size) : NULL;
      if (size)
        g_byte_array_append (output, other, size);
      g_byte_array_append (output, &end, 1);
      if (output->len > SERVERS_LIMIT)
        {
          g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_MESSAGE_TOO_LARGE, "Minecraft servers.dat exceeds its size limit");
          return FALSE;
        }
    }
  gsize list_end = output->len;
  const gsize offset = view->document ? view->servers.start : 3;
  if (view->document)
    g_byte_array_append (output, old.data + view->servers.end, old.size - view->servers.end);
  else
    g_byte_array_append (output, &end, 1);
  g_autofree gchar *filename = g_file_get_path (view->file);
  if (!mesh_fs_ensure_parent (filename, error))
    return FALSE;
  g_autofree gchar *etag = NULL;
  if (!view->document)
    {
      gsize written;
      g_autoptr (GFileOutputStream) stream = g_file_create (view->file, G_FILE_CREATE_NONE, NULL, error);
      if (!stream || !g_output_stream_write_all (G_OUTPUT_STREAM (stream), output->data, output->len, &written, NULL, error) ||
          !g_output_stream_close (G_OUTPUT_STREAM (stream), NULL, error))
        return FALSE;
      etag = g_file_output_stream_get_etag (stream);
    }
  else if (!g_file_replace_contents (view->file, (const gchar *) output->data, output->len, view->etag, TRUE,
                                     G_FILE_CREATE_REPLACE_DESTINATION, &etag, NULL, error))
    return FALSE;
  g_free (view->etag);
  view->etag = g_steal_pointer (&etag);
  g_clear_pointer (&view->document, g_bytes_unref);
  view->document = g_byte_array_free_to_bytes (g_steal_pointer (&output));
  view->servers = (NbtTag){ .type = NBT_LIST, .start = offset, .payload = offset + 10, .end = list_end };
  view->dirty = FALSE;
  return TRUE;
}

static void
report (GtkWidget *page, const GError *error)
{
  if (error && gtk_widget_get_root (page))
    mesh_custom_message_box_show (page, _ ("Error"), error->message);
}

static gboolean
save_due (gpointer data)
{
  GtkWidget *page = data;
  view_for (page)->timer = 0;
  g_autoptr (GError) error = NULL;
  if (!save (page, &error))
    report (page, error);
  return G_SOURCE_REMOVE;
}

static void
schedule_save (GtkWidget *page)
{
  ServersPage *view = view_for (page);
  view->dirty = TRUE;
  if (view->timer)
    g_source_remove (view->timer);
  view->timer = g_timeout_add_seconds (5, save_due, page);
}

static void
field_edited (GtkEditable *field, GtkWidget *page)
{
  ServersPage *view = view_for (page);
  if (view->reading)
    return;
  ServerRow *row = gtk_single_selection_get_selected_item (view->selection);
  if (!row || mesh_instance_is_running (view->instance))
    return;
  gchar **target = field == view->name ? &row->name : &row->address;
  if (g_set_str (target, gtk_editable_get_text (field)))
    {
      g_signal_emit (row, row_changed, 0);
      schedule_save (page);
    }
}

static void
resources_changed (GtkDropDown *box, GParamSpec *property, GtkWidget *page)
{
  (void) property;
  ServersPage *view = view_for (page);
  ServerRow *row = gtk_single_selection_get_selected_item (view->selection);
  guint which = gtk_drop_down_get_selected (box);
  if (!view->reading && row && !mesh_instance_is_running (view->instance) && which <= 2 && row->resources != which)
    {
      row->resources = which;
      schedule_save (page);
    }
}

static void
changed_on_disk (GFileMonitor *monitor, GFile *file, GFile *other, GFileMonitorEvent event, GtkWidget *page)
{
  (void) monitor;
  ServersPage *view = view_for (page);
  if (!(g_file_equal (file, view->file) || (other && g_file_equal (other, view->file))))
    return;
  if (event == G_FILE_MONITOR_EVENT_CHANGED || event == G_FILE_MONITOR_EVENT_ATTRIBUTE_CHANGED)
    return;
  g_autoptr (GError) error = NULL;
  if (!load (page, &error))
    report (page, error);
}

static void
monitor_state (GtkWidget *page)
{
  ServersPage *view = view_for (page);
  gboolean monitor = view->opened && mesh_instance_is_running (view->instance);
  if (monitor && !view->monitor)
    {
      g_autoptr (GFile) folder = g_file_get_parent (view->file);
      view->monitor = g_file_monitor_directory (folder, G_FILE_MONITOR_WATCH_MOVES, NULL, NULL);
      if (view->monitor)
        g_signal_connect_object (view->monitor, "changed", G_CALLBACK (changed_on_disk), page, 0);
    }
  else if (!monitor && view->monitor)
    {
      g_file_monitor_cancel (view->monitor);
      g_clear_object (&view->monitor);
    }
}

static void
running_changed (MeshInstance *instance, gboolean running, GtkWidget *page)
{
  (void) instance;
  g_autoptr (GError) error = NULL;
  if (!(running ? save (page, &error) : load (page, &error)))
    report (page, error);
  monitor_state (page);
  update_form (page);
}

static void
opened (GtkWidget *page)
{
  view_for (page)->opened = TRUE;
  g_autoptr (GError) error = NULL;
  if (!load (page, &error))
    report (page, error);
  monitor_state (page);
}

static void
closed (GtkWidget *page)
{
  ServersPage *view = view_for (page);
  view->opened = FALSE;
  if (view->popover)
    gtk_popover_popdown (view->popover);
  monitor_state (page);
}

static void
server_action (GSimpleAction *action, GVariant *parameter, gpointer data)
{
  (void) parameter;
  GtkWidget *page = data;
  ServersPage *view = view_for (page);
  if (!view->loaded || mesh_instance_is_running (view->instance))
    return;
  const gchar *name = g_action_get_name (G_ACTION (action));
  guint which = gtk_single_selection_get_selected (view->selection);
  ServerRow *row = gtk_single_selection_get_selected_item (view->selection);
  guint count = g_list_model_get_n_items (G_LIST_MODEL (view->rows));
  if (g_str_equal (name, "add"))
    {
      g_autoptr (GObject) created = g_object_new (server_row_get_type (), NULL);
      guint position = row ? which + 1 : count;
      g_list_store_insert (view->rows, position, created);
      gtk_single_selection_set_selected (view->selection, position);
    }
  else if (!row)
    return;
  else if (g_str_equal (name, "remove"))
    g_list_store_remove (view->rows, which);
  else if (g_str_equal (name, "join"))
    {
      g_autoptr (GError) error = NULL;
      if (!save (page, &error))
        {
          report (page, error);
          return;
        }
      g_autoptr (MeshQuickPlayTarget) target = mesh_quick_play_multiplayer (row->address);
      view->launch (view->instance, TRUE, target, view->data);
      return;
    }
  else
    {
      gboolean up = g_str_equal (name, "up");
      if ((up && which == 0) || (!up && which + 1 >= count))
        return;
      guint start = up ? which - 1 : which;
      g_autoptr (GObject) first = g_list_model_get_item (G_LIST_MODEL (view->rows), start);
      g_autoptr (GObject) second = g_list_model_get_item (G_LIST_MODEL (view->rows), start + 1);
      gpointer swap[] = { second, first };
      g_list_store_splice (view->rows, start, 2, swap, 2);
      gtk_single_selection_set_selected (view->selection, up ? which - 1 : which + 1);
    }
  schedule_save (page);
  update_form (page);
}

static void
update_cell (ServerRow *row, GtkListItem *item)
{
  GtkWidget *cell = gtk_list_item_get_child (item);
  GtkLabel *label = GTK_LABEL (GTK_IS_BOX (cell) ? gtk_widget_get_last_child (cell) : cell);
  gtk_label_set_text (label, GTK_IS_BOX (cell) ? row->name : row->address);
}

static void
setup_cell (GtkSignalListItemFactory *factory, GtkListItem *item, gpointer address)
{
  (void) factory;
  GtkWidget *label = gtk_label_new (NULL);
  gtk_label_set_xalign (GTK_LABEL (label), 0);
  gtk_label_set_ellipsize (GTK_LABEL (label), PANGO_ELLIPSIZE_END);
  GtkWidget *cell = label;
  if (!address)
    {
      cell = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 6);
      GtkWidget *icon = gtk_image_new ();
      gtk_image_set_pixel_size (GTK_IMAGE (icon), 48);
      gtk_box_append (GTK_BOX (cell), icon);
      gtk_box_append (GTK_BOX (cell), label);
    }
  g_object_set_data (G_OBJECT (cell), "mesh-server-cell", item);
  gtk_list_item_set_child (item, cell);
}

static void
bind_cell (GtkSignalListItemFactory *factory, GtkListItem *item, gpointer address)
{
  (void) factory;
  ServerRow *row = gtk_list_item_get_item (item);
  GtkWidget *cell = gtk_list_item_get_child (item);
  update_cell (row, item);
  g_signal_connect_object (row, "changed", G_CALLBACK (update_cell), item, 0);
  if (!address)
    {
      GtkImage *image = GTK_IMAGE (gtk_widget_get_first_child (cell));
      g_autoptr (GdkTexture) texture = NULL;
      if (row->icon && *row->icon)
        {
          const gchar *data = g_str_has_prefix (row->icon, "data:image/png;base64,") ? row->icon + 22 : row->icon;
          gsize length;
          g_autofree guchar *raw = g_base64_decode (data, &length);
          g_autoptr (GBytes) bytes = g_bytes_new (raw, length);
          if (length <= 1024 * 1024)
            texture = gdk_texture_new_from_bytes (bytes, NULL);
        }
      if (texture)
        gtk_image_set_from_paintable (image, GDK_PAINTABLE (texture));
      else
        gtk_image_set_from_icon_name (image, "network-server-symbolic");
    }
}

static void
unbind_cell (GtkSignalListItemFactory *factory, GtkListItem *item, gpointer address)
{
  (void) factory;
  (void) address;
  gpointer row = gtk_list_item_get_item (item);
  if (row)
    g_signal_handlers_disconnect_by_func (row, update_cell, item);
}

static void
append_column (GtkColumnView *table, gboolean address)
{
  GtkListItemFactory *factory = gtk_signal_list_item_factory_new ();
  g_signal_connect (factory, "setup", G_CALLBACK (setup_cell), GINT_TO_POINTER (address));
  g_signal_connect (factory, "bind", G_CALLBACK (bind_cell), GINT_TO_POINTER (address));
  g_signal_connect (factory, "unbind", G_CALLBACK (unbind_cell), GINT_TO_POINTER (address));
  g_autoptr (GtkColumnViewColumn) column = gtk_column_view_column_new (
      (address ? C_ ("ServersModel|", "Address") : C_ ("ServersModel|", "Name")), factory);
  gtk_column_view_column_set_expand (column, !address);
  gtk_column_view_column_set_resizable (column, TRUE);
  gtk_column_view_append_column (table, column);
}

static void
menu_closed (GtkPopover *popover, GtkWidget *page)
{
  view_for (page)->popover = NULL;
  mesh_gui_remove_closed_popover (popover);
}

static void
context_menu (GtkGestureClick *gesture, gint presses, gdouble x, gdouble y, GtkWidget *page)
{
  (void) gesture;
  (void) presses;
  ServersPage *view = view_for (page);
  if (view->popover)
    return;
  for (GtkWidget *picked = gtk_widget_pick (view->table, x, y, GTK_PICK_DEFAULT);
       picked && picked != view->table; picked = gtk_widget_get_parent (picked))
    {
      GtkListItem *item = g_object_get_data (G_OBJECT (picked), "mesh-server-cell");
      if (item)
        {
          gtk_single_selection_set_selected (view->selection, gtk_list_item_get_position (item));
          break;
        }
    }
  g_autoptr (GMenuModel) model = mesh_action_bar_create_context_menu (view->toolbar);
  view->popover = GTK_POPOVER (gtk_popover_menu_new_from_model (model));
  gtk_widget_set_parent (GTK_WIDGET (view->popover), view->table);
  const GdkRectangle point = { (gint) x, (gint) y, 1, 1 };
  gtk_popover_set_pointing_to (view->popover, &point);
  g_signal_connect_object (view->popover, "closed", G_CALLBACK (menu_closed), page, 0);
  gtk_popover_popup (view->popover);
}

MeshPageSpec
mesh_servers_page_new (MeshInstance *instance, void (*launch) (MeshInstance *, gboolean, MeshQuickPlayTarget *, gpointer), gpointer data)
{
  GtkWidget *page = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 8);
  GtkBox *content = GTK_BOX (gtk_box_new (GTK_ORIENTATION_VERTICAL, 8));
  ServersPage *view = g_new0 (ServersPage, 1);
  view->instance = g_object_ref (instance);
  const gchar *game = mesh_instance_path (instance, MESH_INSTANCE_GAME_ROOT);
  g_autofree gchar *path = g_build_filename (game ? game : mesh_instance_root (instance), "servers.dat", NULL);
  view->file = g_file_new_for_path (path);
  view->launch = launch;
  view->data = data;
  view->rows = g_list_store_new (server_row_get_type ());
  view->selection = gtk_single_selection_new (G_LIST_MODEL (g_object_ref (view->rows)));
  gtk_single_selection_set_autoselect (view->selection, FALSE);
  gtk_single_selection_set_can_unselect (view->selection, TRUE);
  g_object_set_data_full (G_OBJECT (page), "mesh-servers-page", view, free_view);
  view->actions = g_simple_action_group_new ();
  const gchar *labels[] = { NC_ ("ServersPage|", "Add"), NC_ ("ServersPage|", "Remove"), NC_ ("ServersPage|", "Move Up"), NC_ ("ServersPage|", "Move Down"), NC_ ("ServersPage|", "Join") };
  const gchar *keys[] = { "add", "remove", "up", "down", "join" };
  view->toolbar = mesh_action_bar_new (GTK_BOX (page), GTK_WIDGET (content), "serversToolBar");
  for (guint i = 0; i < G_N_ELEMENTS (labels); ++i)
    {
      g_autoptr (GSimpleAction) action = g_simple_action_new (keys[i], NULL);
      g_signal_connect_object (action, "activate", G_CALLBACK (server_action), page, 0);
      g_action_map_add_action (G_ACTION_MAP (view->actions), G_ACTION (action));
      g_autofree gchar *detailed = g_strconcat ("server-page.", keys[i], NULL);
      GtkWidget *button = mesh_action_bar_add_action (view->toolbar, g_dpgettext2 (GETTEXT_PACKAGE, "ServersPage|", labels[i]), NULL, NULL, detailed, FALSE, NULL);
      if (i == 0 || i == G_N_ELEMENTS (labels) - 1)
        mesh_action_bar_promote (view->toolbar, button);
    }
  gtk_widget_insert_action_group (page, "server-page", G_ACTION_GROUP (view->actions));
  view->table = gtk_column_view_new (GTK_SELECTION_MODEL (g_object_ref (view->selection)));
  append_column (GTK_COLUMN_VIEW (view->table), FALSE);
  append_column (GTK_COLUMN_VIEW (view->table), TRUE);
  GtkWidget *scroll = gtk_scrolled_window_new ();
  gtk_widget_set_vexpand (scroll, TRUE);
  gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (scroll), view->table);
  gtk_box_append (content, scroll);
  GtkGrid *settings = GTK_GRID (gtk_grid_new ());
  gtk_grid_set_row_spacing (settings, 6);
  gtk_grid_set_column_spacing (settings, 8);
  view->name = GTK_EDITABLE (gtk_entry_new ());
  view->address = GTK_EDITABLE (gtk_entry_new ());
  view->resources = GTK_DROP_DOWN (gtk_drop_down_new_from_strings ((const gchar *[]){
      C_ ("ServersPage|", "Ask to download"), C_ ("ServersPage|", "Always download"), C_ ("ServersPage|", "Never download"), NULL }));
  const gchar *field_names[] = { NC_ ("ServersPage|", "Name"), NC_ ("ServersPage|", "Address"), NC_ ("ServersPage|", "Resources") };
  GtkWidget *fields[] = { GTK_WIDGET (view->name), GTK_WIDGET (view->address), GTK_WIDGET (view->resources) };
  for (guint i = 0; i < G_N_ELEMENTS (fields); ++i)
    {
      GtkWidget *label = gtk_label_new (g_dpgettext2 (GETTEXT_PACKAGE, "ServersPage|", field_names[i]));
      gtk_label_set_xalign (GTK_LABEL (label), 0);
      gtk_label_set_mnemonic_widget (GTK_LABEL (label), fields[i]);
      gtk_widget_set_hexpand (fields[i], TRUE);
      gtk_grid_attach (settings, label, 0, i, 1, 1);
      gtk_grid_attach (settings, fields[i], 1, i, 1, 1);
    }
  gtk_box_append (content, GTK_WIDGET (settings));
  g_signal_connect_object (view->selection, "notify::selected-item", G_CALLBACK (selection_changed), page, 0);
  g_signal_connect_object (view->name, "changed", G_CALLBACK (field_edited), page, 0);
  g_signal_connect_object (view->address, "changed", G_CALLBACK (field_edited), page, 0);
  g_signal_connect_object (view->resources, "notify::selected", G_CALLBACK (resources_changed), page, 0);
  g_signal_connect_object (instance, "running-status-changed", G_CALLBACK (running_changed), page, 0);
  GtkGesture *click = gtk_gesture_click_new ();
  gtk_gesture_single_set_button (GTK_GESTURE_SINGLE (click), GDK_BUTTON_SECONDARY);
  g_signal_connect_object (click, "pressed", G_CALLBACK (context_menu), page, 0);
  gtk_widget_add_controller (view->table, GTK_EVENT_CONTROLLER (click));
  update_form (page);
  return (MeshPageSpec){ .id = "servers", .title = C_ ("ServersPage|", "Servers"), .help = "Servers-management", .apply = save, .opened = opened, .closed = closed, .content = page };
}
