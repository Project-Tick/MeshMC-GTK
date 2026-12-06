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

#include "mesh-account-list.h"
#include "mesh-config.h"

struct _MeshAccountList
{
  GObject parent_instance;
  GListStore *store;
  MeshMinecraftAccount *selected;
  gchar *path;
  gboolean autosave;
#ifdef MESH_MINECRAFT_HTTP
  GQueue refresh_queue;
  MeshTask *refresh;
  SoupSession *session;
  GSource *refresh_timer;
  gchar *client_id;
#endif
};

G_DEFINE_FINAL_TYPE (MeshAccountList, mesh_account_list, G_TYPE_OBJECT)

static guint default_changed_signal;

static void
finalize (GObject *object)
{
  MeshAccountList *list = MESH_ACCOUNT_LIST (object);
  g_clear_object (&list->selected);
  g_clear_object (&list->store);
  g_free (list->path);
#ifdef MESH_MINECRAFT_HTTP
  if (list->refresh_timer)
    {
      g_source_destroy (list->refresh_timer);
      g_clear_pointer (&list->refresh_timer, g_source_unref);
    }
  if (list->refresh)
    {
      g_signal_handlers_disconnect_by_data (list->refresh, list);
      mesh_task_abort (list->refresh);
      g_clear_object (&list->refresh);
    }
  g_queue_clear_full (&list->refresh_queue, g_object_unref);
  g_clear_object (&list->session);
  g_free (list->client_id);
#endif
  G_OBJECT_CLASS (mesh_account_list_parent_class)->finalize (object);
}

static void
mesh_account_list_class_init (MeshAccountListClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = finalize;
  default_changed_signal = g_signal_new ("default-account-changed", G_TYPE_FROM_CLASS (klass),
                                         G_SIGNAL_RUN_LAST, 0, NULL, NULL, NULL, G_TYPE_NONE, 0);
}

static void
mesh_account_list_init (MeshAccountList *list)
{
  list->store = g_list_store_new (MESH_TYPE_MINECRAFT_ACCOUNT);
}

MeshAccountList *
mesh_account_list_new (const gchar *path, gboolean autosave)
{
  MeshAccountList *list = g_object_new (MESH_TYPE_ACCOUNT_LIST, NULL);
  list->path = mesh_fs_absolute (path);
  list->autosave = autosave;
  return list;
}

GListModel *
mesh_account_list_model (MeshAccountList *list)
{
  return G_LIST_MODEL (list->store);
}

static void
account_changed (MeshMinecraftAccount *account, MeshAccountList *list)
{
  GListModel *model = mesh_account_list_model (list);
  guint position;
  if (!g_list_store_find (list->store, account, &position))
    return;
  g_list_model_items_changed (model, position, 1, 1);
  if (list->autosave)
    mesh_account_list_save (list, NULL);
}

gboolean
mesh_account_list_load (MeshAccountList *list, GError **error)
{
  g_autoptr (GError) read_error = NULL;
  g_autoptr (JsonNode) document = mesh_json_read (list->path, TRUE, &read_error);
  if (!document)
    {
      if (g_error_matches (read_error, G_FILE_ERROR, G_FILE_ERROR_NOENT))
        return TRUE;
      g_propagate_error (error, g_steal_pointer (&read_error));
      return FALSE;
    }
  JsonObject *root = mesh_json_require_object (document, "Account list", error);
  gint64 version;
  if (!root || !mesh_json_require_integer (json_object_get_member (root, "formatVersion"), "formatVersion", 3, 3, &version, error))
    return FALSE;
  JsonArray *rows = mesh_json_require_array (json_object_get_member (root, "accounts"), "accounts", error);
  if (!rows)
    return FALSE;
  g_autoptr (GHashTable) seen = g_hash_table_new (g_str_hash, g_str_equal);
  g_autoptr (GPtrArray) accounts = g_ptr_array_new_with_free_func (g_object_unref);
  MeshMinecraftAccount *selected = NULL;
  for (guint i = 0; i < json_array_get_length (rows); ++i)
    {
      JsonObject *record = mesh_json_require_object (json_array_get_element (rows, i), "Account", NULL);
      g_autoptr (MeshMinecraftAccount) account = record ? mesh_minecraft_account_read (record, NULL) : NULL;
      if (!account)
        continue;
      const gchar *xid = mesh_minecraft_account_xid (account);
      if (*xid && !g_hash_table_add (seen, (gpointer) xid))
        continue;
      gboolean active = FALSE;
      if (mesh_json_require_boolean (json_object_get_member (record, "active"), "active", &active, NULL) && active)
        selected = account;
      g_signal_connect_object (account, "changed", G_CALLBACK (account_changed), list, 0);
      g_ptr_array_add (accounts, g_steal_pointer (&account));
    }
  g_set_object (&list->selected, selected);
  g_list_store_splice (list->store, 0, g_list_model_get_n_items (mesh_account_list_model (list)), accounts->pdata, accounts->len);
  return TRUE;
}

gboolean
mesh_account_list_save (MeshAccountList *list, GError **error)
{
  g_autoptr (JsonNode) document = json_node_new (JSON_NODE_OBJECT);
  JsonObject *root = json_object_new ();
  json_node_take_object (document, root);
  json_object_set_int_member (root, "formatVersion", 3);
  JsonArray *rows = json_array_new ();
  GListModel *model = mesh_account_list_model (list);
  for (guint i = 0; i < g_list_model_get_n_items (model); ++i)
    {
      g_autoptr (MeshMinecraftAccount) account = g_list_model_get_item (model, i);
      JsonObject *record = mesh_minecraft_account_write (account);
      json_object_remove_member (record, "active");
      if (account == list->selected)
        json_object_set_boolean_member (record, "active", TRUE);
      json_array_add_object_element (rows, record);
    }
  json_object_set_array_member (root, "accounts", rows);
  if (!mesh_fs_ensure_parent (list->path, error))
    return FALSE;
  g_autoptr (GBytes) bytes = mesh_json_to_text (document, TRUE);
  gsize length;
  const gchar *text = g_bytes_get_data (bytes, &length);
  g_autoptr (GFile) file = g_file_new_for_path (list->path);
  return g_file_replace_contents (file, text, length, NULL, FALSE, G_FILE_CREATE_PRIVATE | G_FILE_CREATE_REPLACE_DESTINATION,
                                  NULL, NULL, error);
}

MeshMinecraftAccount *
mesh_account_list_default (MeshAccountList *list)
{
  return list->selected;
}

gboolean
mesh_account_list_set_default (MeshAccountList *list, MeshMinecraftAccount *account, GError **error)
{
  if (account && !g_list_store_find (list->store, account, NULL))
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_NOT_FOUND, "Account is not in this list");
      return FALSE;
    }
  g_autoptr (MeshMinecraftAccount) previous = list->selected ? g_object_ref (list->selected) : NULL;
  g_set_object (&list->selected, account);
  if (!list->autosave || mesh_account_list_save (list, error))
    {
      if (previous != account)
        g_signal_emit (list, default_changed_signal, 0);
      return TRUE;
    }
  g_set_object (&list->selected, previous);
  return FALSE;
}

static MeshMinecraftAccount *
find (MeshAccountList *list, const gchar *value, const gchar *(*field) (MeshMinecraftAccount *) )
{
  if (!value || !*value)
    return NULL;
  GListModel *model = mesh_account_list_model (list);
  for (guint i = 0; i < g_list_model_get_n_items (model); ++i)
    {
      g_autoptr (MeshMinecraftAccount) account = g_list_model_get_item (model, i);
      if (g_strcmp0 (field (account), value) == 0)
        return g_steal_pointer (&account);
    }
  return NULL;
}

MeshMinecraftAccount *
mesh_account_list_find_profile (MeshAccountList *list, const gchar *name)
{
  return find (list, name, mesh_minecraft_account_profile_name);
}

MeshMinecraftAccount *
mesh_account_list_find_id (MeshAccountList *list, const gchar *id)
{
  return find (list, id, mesh_minecraft_account_id);
}

MeshMinecraftAccount *
mesh_account_list_find_xid (MeshAccountList *list, const gchar *xid)
{
  return find (list, xid, mesh_minecraft_account_xid);
}

MeshMinecraftAccount *
mesh_account_list_add (MeshAccountList *list, MeshMinecraftAccount *account, GError **error)
{
  g_autoptr (MeshMinecraftAccount) existing = mesh_account_list_find_xid (list, mesh_minecraft_account_xid (account));
  if (existing)
    {
      if (existing != account)
        {
          g_autoptr (JsonObject) record = mesh_minecraft_account_write (account);
          if (!mesh_minecraft_account_set_data (existing, record, error))
            return NULL;
        }
      return g_steal_pointer (&existing);
    }
  if (g_list_store_find (list->store, account, NULL))
    return g_object_ref (account);
  g_list_store_append (list->store, account);
  if (list->autosave && !mesh_account_list_save (list, error))
    {
      g_list_store_remove (list->store, g_list_model_get_n_items (mesh_account_list_model (list)) - 1);
      return NULL;
    }
  g_signal_connect_object (account, "changed", G_CALLBACK (account_changed), list, 0);
  return g_object_ref (account);
}

gboolean
mesh_account_list_remove (MeshAccountList *list, MeshMinecraftAccount *account, GError **error)
{
  guint position;
  if (!g_list_store_find (list->store, account, &position))
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_NOT_FOUND, "Account is not in this list");
      return FALSE;
    }
  g_autoptr (MeshMinecraftAccount) guard = g_object_ref (account);
  gboolean selected = list->selected == account;
  if (selected)
    g_clear_object (&list->selected);
  g_list_store_remove (list->store, position);
  if (list->autosave && !mesh_account_list_save (list, error))
    {
      g_list_store_insert (list->store, position, account);
      if (selected)
        {
          g_set_object (&list->selected, account);
          g_signal_emit (list, default_changed_signal, 0);
        }
      return FALSE;
    }
  g_signal_handlers_disconnect_by_data (account, list);
  return TRUE;
}

#ifdef MESH_MINECRAFT_HTTP
static void
refresh_next (MeshAccountList *list);

static void
refresh_finished (MeshTask *task, MeshAccountList *list)
{
  (void) task;
  g_clear_object (&list->refresh);
  refresh_next (list);
}

static void
refresh_next (MeshAccountList *list)
{
  if (list->refresh || !list->session || !list->client_id || !*list->client_id)
    return;
  while (!g_queue_is_empty (&list->refresh_queue))
    {
      g_autoptr (MeshMinecraftAccount) account = g_queue_pop_head (&list->refresh_queue);
      if (!g_list_store_find (list->store, account, NULL) || !mesh_minecraft_account_should_refresh (account))
        continue;
      const MeshAccountOptions options = { .operation = MESH_ACCOUNT_REFRESH, .client_id = list->client_id };
      list->refresh = mesh_account_task_new (account, list->session, &options);
      g_signal_connect_object (list->refresh, "finished", G_CALLBACK (refresh_finished), list, 0);
      mesh_task_start (list->refresh);
      return;
    }
}

static gboolean
refresh_due (gpointer data)
{
  MeshAccountList *list = data;
  GListModel *model = mesh_account_list_model (list);
  MeshMinecraftAccount *preferred = mesh_account_list_default (list);
  if (preferred && mesh_minecraft_account_should_refresh (preferred) && !g_queue_find (&list->refresh_queue, preferred))
    g_queue_push_head (&list->refresh_queue, g_object_ref (preferred));
  for (guint i = 0; i < g_list_model_get_n_items (model); ++i)
    {
      g_autoptr (MeshMinecraftAccount) account = g_list_model_get_item (model, i);
      if (account != preferred && mesh_minecraft_account_should_refresh (account) && !g_queue_find (&list->refresh_queue, account))
        g_queue_push_tail (&list->refresh_queue, g_object_ref (account));
    }
  refresh_next (list);
  return G_SOURCE_CONTINUE;
}

void
mesh_account_list_enable_refresh (MeshAccountList *list, SoupSession *session, const gchar *client_id)
{
  if (list->refresh_timer)
    {
      g_source_destroy (list->refresh_timer);
      g_clear_pointer (&list->refresh_timer, g_source_unref);
    }
  g_set_object (&list->session, session);
  g_set_str (&list->client_id, client_id ? client_id : mesh_build_config.msa_client_id);
  if (!session || !*list->client_id)
    {
      if (list->refresh)
        mesh_task_abort (list->refresh);
      g_queue_clear_full (&list->refresh_queue, g_object_unref);
      return;
    }
  list->refresh_timer = g_timeout_source_new_seconds (60);
  g_source_set_callback (list->refresh_timer, refresh_due, list, NULL);
  g_source_set_ready_time (list->refresh_timer, 0);
  g_source_attach (list->refresh_timer, g_main_context_get_thread_default ());
}

void
mesh_account_list_request_refresh (MeshAccountList *list, MeshMinecraftAccount *account)
{
  if (!g_queue_find (&list->refresh_queue, account))
    g_queue_push_head (&list->refresh_queue, g_object_ref (account));
  refresh_next (list);
}
#endif
