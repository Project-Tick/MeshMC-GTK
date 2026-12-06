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

#include "mesh-instance-list.h"

#include <errno.h>

#include <glib/gstdio.h>

#include "mesh-file-system.h"
#include "mesh-ini-file.h"
#include "mesh-ini-settings-object.h"
#include "mesh-instance-shortcuts.h"
#include "mesh-json.h"
#include "mesh-minecraft-instance.h"
#include "mesh-null-instance.h"
#include "mesh-pack-contents.h"
#include "mesh-zip.h"

#define STAGING_ROOT "_LAUNCHER_TEMP"

struct _MeshInstanceList
{
  GObject parent;
  MeshSettings *settings;
  MeshInstanceProvider provider;
  GListStore *model;
  GPtrArray *roots;
  gchar *primary;
  gchar *group_file;
  GHashTable *groups_by_instance;
  GHashTable *group_names;
  GHashTable *collapsed;
  GPtrArray *monitors;
  GMainContext *context;
  GSource *refresh;
};

G_DEFINE_TYPE (MeshInstanceList, mesh_instance_list, G_TYPE_OBJECT)

enum
{
  INSTANCES_CHANGED,
  GROUPS_CHANGED,
  INSTANCE_CHANGED,
  INSTANCE_SELECTED,
  SIGNAL_COUNT
};
static guint signals[SIGNAL_COUNT];

static GHashTable *
string_set (void)
{
  return g_hash_table_new_full (g_str_hash, g_str_equal, g_free, NULL);
}

static void
monitor_free (gpointer data)
{
  g_file_monitor_cancel (data);
  g_object_unref (data);
}

static void
clear_refresh (MeshInstanceList *list)
{
  if (list->refresh)
    {
      g_source_destroy (list->refresh);
      g_clear_pointer (&list->refresh, g_source_unref);
    }
}

static void
list_finalize (GObject *object)
{
  MeshInstanceList *list = MESH_INSTANCE_LIST (object);
  clear_refresh (list);
  g_ptr_array_unref (list->monitors);
  g_ptr_array_unref (list->roots);
  g_hash_table_unref (list->groups_by_instance);
  g_hash_table_unref (list->group_names);
  g_hash_table_unref (list->collapsed);
  g_main_context_unref (list->context);
  g_object_unref (list->model);
  g_clear_object (&list->settings);
  if (list->provider.destroy)
    list->provider.destroy (list->provider.data);
  g_free (list->primary);
  g_free (list->group_file);
  G_OBJECT_CLASS (mesh_instance_list_parent_class)->finalize (object);
}

static void
mesh_instance_list_class_init (MeshInstanceListClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = list_finalize;
  const GType type = G_TYPE_FROM_CLASS (klass);
  signals[INSTANCES_CHANGED] = g_signal_new ("instances-changed", type, G_SIGNAL_RUN_LAST, 0,
                                             NULL, NULL, NULL, G_TYPE_NONE, 0);
  signals[GROUPS_CHANGED] = g_signal_new ("groups-changed", type, G_SIGNAL_RUN_LAST, 0,
                                          NULL, NULL, NULL, G_TYPE_NONE, 0);
  signals[INSTANCE_CHANGED] = g_signal_new ("instance-changed", type, G_SIGNAL_RUN_LAST, 0,
                                            NULL, NULL, NULL, G_TYPE_NONE, 1, MESH_TYPE_INSTANCE);
  signals[INSTANCE_SELECTED] = g_signal_new ("instance-selected", type, G_SIGNAL_RUN_LAST, 0,
                                             NULL, NULL, NULL, G_TYPE_NONE, 1, G_TYPE_STRING);
}

static void
mesh_instance_list_init (MeshInstanceList *list)
{
  list->model = g_list_store_new (MESH_TYPE_INSTANCE);
  list->roots = g_ptr_array_new_with_free_func (g_free);
  list->monitors = g_ptr_array_new_with_free_func (monitor_free);
  list->groups_by_instance = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, g_free);
  list->group_names = string_set ();
  list->collapsed = string_set ();
  list->context = g_main_context_ref_thread_default ();
}

GListModel *
mesh_instance_list_model (MeshInstanceList *list)
{
  return G_LIST_MODEL (list->model);
}

MeshInstance *
mesh_instance_list_find (MeshInstanceList *list, const gchar *id)
{
  GListModel *model = mesh_instance_list_model (list);
  for (guint i = 0; i < g_list_model_get_n_items (model); ++i)
    {
      g_autoptr (MeshInstance) instance = g_list_model_get_item (model, i);
      if (g_strcmp0 (id, mesh_instance_id (instance)) == 0)
        return g_steal_pointer (&instance);
    }
  return NULL;
}

const gchar *
mesh_instance_list_primary (MeshInstanceList *list)
{
  return list->primary;
}

GPtrArray *
mesh_instance_list_roots (MeshInstanceList *list)
{
  return list->roots;
}

gchar **
mesh_instance_list_decode_roots (const gchar *text)
{
  g_autoptr (GPtrArray) roots = g_ptr_array_new_with_free_func (g_free);
  if (text && *text)
    {
      g_autoptr (GBytes) bytes = g_bytes_new_static (text, strlen (text));
      g_autoptr (JsonNode) node = mesh_json_parse (bytes, TRUE, NULL);
      if (node && JSON_NODE_HOLDS_ARRAY (node))
        {
          JsonArray *array = json_node_get_array (node);
          for (guint i = 0; i < json_array_get_length (array); ++i)
            {
              const gchar *path = mesh_json_require_string (json_array_get_element (array, i), NULL, NULL);
              if (path && *path)
                g_ptr_array_add (roots, g_strdup (path));
            }
        }
    }
  g_ptr_array_add (roots, NULL);
  return (gchar **) g_ptr_array_free (g_steal_pointer (&roots), FALSE);
}

gchar *
mesh_instance_list_encode_roots (const gchar *const *roots)
{
  JsonArray *array = json_array_new ();
  for (; roots && *roots; ++roots)
    json_array_add_string_element (array, *roots);
  g_autoptr (JsonNode) node = json_node_new (JSON_NODE_ARRAY);
  json_node_take_array (node, array);
  g_autoptr (GBytes) bytes = mesh_json_to_text (node, FALSE);
  gsize length;
  const gchar *text = g_bytes_get_data (bytes, &length);
  return g_strndup (text, length);
}

static const gchar *
setting_string (GVariant *value)
{
  return value && g_variant_is_of_type (value, G_VARIANT_TYPE_STRING) ? g_variant_get_string (value, NULL) : NULL;
}

static gboolean
refresh_idle (gpointer data)
{
  MeshInstanceList *list = data;
  g_clear_pointer (&list->refresh, g_source_unref);
  g_autoptr (GError) error = NULL;
  if (!mesh_instance_list_reload (list, &error))
    g_warning ("Cannot refresh instances: %s", error->message);
  return G_SOURCE_REMOVE;
}

static void
instances_root_changed (GFileMonitor *monitor, GFile *file, GFile *other, GFileMonitorEvent event, MeshInstanceList *list)
{
  (void) monitor;
  (void) file;
  (void) other;
  (void) event;
  if (!list->refresh)
    {
      list->refresh = g_idle_source_new ();
      g_source_set_callback (list->refresh, refresh_idle, list, NULL);
      g_source_attach (list->refresh, list->context);
    }
}

static void
add_root (GPtrArray *roots, GHashTable *identities, const gchar *path)
{
  if (!path || !*path || !g_file_test (path, G_FILE_TEST_IS_DIR))
    return;
  g_autofree gchar *absolute = mesh_fs_absolute (path);
  g_autoptr (GFile) file = g_file_new_for_path (absolute);
  g_autoptr (GFileInfo) info = g_file_query_info (file, G_FILE_ATTRIBUTE_ID_FILE, G_FILE_QUERY_INFO_NONE, NULL, NULL);
  const gchar *key = info ? g_file_info_get_attribute_string (info, G_FILE_ATTRIBUTE_ID_FILE) : NULL;
  if (!g_hash_table_add (identities, g_strdup (key ? key : absolute)))
    return;
  g_ptr_array_add (roots, g_steal_pointer (&absolute));
}

gboolean
mesh_instance_list_set_roots (MeshInstanceList *list, const gchar *primary, const gchar *const *additional, GError **error)
{
  if (primary && *primary && !mesh_fs_ensure_directory (primary, error))
    return FALSE;
  g_autoptr (GPtrArray) roots = g_ptr_array_new_with_free_func (g_free);
  g_autoptr (GHashTable) unique = string_set ();
  add_root (roots, unique, primary);
  g_autofree gchar *primary_path = roots->len ? g_strdup (roots->pdata[0]) : NULL;
  for (; additional && *additional; ++additional)
    add_root (roots, unique, *additional);
  g_free (list->primary);
  list->primary = g_steal_pointer (&primary_path);
  g_ptr_array_unref (list->roots);
  list->roots = g_steal_pointer (&roots);

  g_ptr_array_set_size (list->monitors, 0);
  for (guint i = 0; i < list->roots->len; ++i)
    {
      g_autoptr (GFile) root = g_file_new_for_path (list->roots->pdata[i]);
      GFileMonitor *monitor = g_file_monitor_directory (root, G_FILE_MONITOR_WATCH_MOVES, NULL, NULL);
      if (!monitor)
        continue;
      g_signal_connect_object (monitor, "changed", G_CALLBACK (instances_root_changed), list, G_CONNECT_DEFAULT);
      g_ptr_array_add (list->monitors, monitor);
    }
  return mesh_instance_list_reload (list, error);
}

static void
config_changed (MeshSettings *settings, MeshSetting *setting, GVariant *value, MeshInstanceList *list)
{
  (void) value;
  const gchar *id = mesh_setting_id (setting);
  if (!g_str_equal (id, "InstanceDir") && !g_str_equal (id, "AdditionalInstanceDirs"))
    return;
  g_autoptr (GVariant) primary = mesh_settings_get (settings, "InstanceDir");
  g_autoptr (GVariant) extra = mesh_settings_get (settings, "AdditionalInstanceDirs");
  g_auto (GStrv) additional = mesh_instance_list_decode_roots (setting_string (extra));
  g_autoptr (GError) error = NULL;
  if (!mesh_instance_list_set_roots (list, setting_string (primary), (const gchar *const *) additional, &error))
    g_warning ("Cannot change instance folders: %s", error->message);
}

static void
config_reset (MeshSettings *settings, MeshSetting *setting, MeshInstanceList *list)
{
  config_changed (settings, setting, NULL, list);
}

MeshInstanceList *
mesh_instance_list_new (MeshSettings *settings, const gchar *primary, const gchar *group_file, const MeshInstanceProvider *provider, GError **error)
{
  g_autoptr (MeshInstanceList) list = g_object_new (MESH_TYPE_INSTANCE_LIST, NULL);
  list->group_file = mesh_fs_absolute (group_file ? group_file : "instgroups.json");
  list->provider = provider ? *provider : mesh_minecraft_instance_provider (NULL, NULL);
  g_autoptr (GVariant) stored_primary = NULL;
  g_autoptr (GVariant) extra = NULL;
  if (settings)
    {
      list->settings = g_object_ref (settings);
      stored_primary = mesh_settings_get (settings, "InstanceDir");
      extra = mesh_settings_get (settings, "AdditionalInstanceDirs");
      g_signal_connect_object (settings, "setting-changed", G_CALLBACK (config_changed), list, G_CONNECT_DEFAULT);
      g_signal_connect_object (settings, "setting-reset", G_CALLBACK (config_reset), list, G_CONNECT_DEFAULT);
    }
  g_auto (GStrv) additional = mesh_instance_list_decode_roots (setting_string (extra));
  if (!mesh_instance_list_set_roots (list, primary ? primary : setting_string (stored_primary),
                                     (const gchar *const *) additional, error))
    return NULL;
  return g_steal_pointer (&list);
}

static gboolean
save_groups (MeshInstanceList *list, GError **error)
{
  JsonObject *groups = json_object_new ();
  GHashTableIter iter;
  gpointer key, value;
  g_hash_table_iter_init (&iter, list->group_names);
  while (g_hash_table_iter_next (&iter, &key, NULL))
    {
      JsonObject *group = json_object_new ();
      json_object_set_boolean_member (group, "hidden", g_hash_table_contains (list->collapsed, key));
      json_object_set_array_member (group, "instances", json_array_new ());
      json_object_set_object_member (groups, key, group);
    }
  g_hash_table_iter_init (&iter, list->groups_by_instance);
  while (g_hash_table_iter_next (&iter, &key, &value))
    {
      JsonNode *group = json_object_get_member (groups, value);
      if (group)
        json_array_add_string_element (json_object_get_array_member (json_node_get_object (group), "instances"), key);
    }

  JsonObject *root = json_object_new ();
  json_object_set_string_member (root, "formatVersion", "1");
  json_object_set_object_member (root, "groups", groups);
  g_autoptr (JsonNode) node = json_node_new (JSON_NODE_OBJECT);
  json_node_take_object (node, root);
  return mesh_json_write (node, list->group_file, error);
}

static gboolean
load_groups (MeshInstanceList *list, GError **error)
{
  g_autofree gchar *legacy = list->primary ? g_build_filename (list->primary, "instgroups.json", NULL) : NULL;
  const gchar *source = list->group_file;
  if (legacy && !g_file_test (source, G_FILE_TEST_EXISTS) && g_file_test (legacy, G_FILE_TEST_EXISTS))
    source = legacy;

  g_autoptr (GError) read_error = NULL;
  g_autoptr (JsonNode) node = mesh_json_read (source, TRUE, &read_error);
  if (!node && !g_error_matches (read_error, G_FILE_ERROR, G_FILE_ERROR_NOENT))
    {
      g_propagate_error (error, g_steal_pointer (&read_error));
      return FALSE;
    }

  JsonObject *groups = NULL;
  if (node)
    {
      JsonObject *root = mesh_json_require_object (node, "Instance groups", error);
      if (!root)
        return FALSE;
      JsonNode *format = json_object_get_member (root, "formatVersion");
      const gchar *version = mesh_json_require_string (format, NULL, NULL);
      gint64 format_number = 0;
      if (g_strcmp0 (version, "1") != 0 &&
          !mesh_json_require_integer (format, "Instance groups format", 1, 1, &format_number, error))
        return FALSE;
      groups = mesh_json_require_object (json_object_get_member (root, "groups"), "Instance groups", error);
      if (!groups)
        return FALSE;
    }

  g_hash_table_remove_all (list->groups_by_instance);
  g_hash_table_remove_all (list->group_names);
  g_hash_table_remove_all (list->collapsed);
  if (groups)
    {
      JsonObjectIter iter;
      const gchar *name;
      JsonNode *record;
      json_object_iter_init (&iter, groups);
      while (json_object_iter_next (&iter, &name, &record))
        {
          JsonObject *group = mesh_json_require_object (record, NULL, NULL);
          JsonArray *instances = group ? mesh_json_require_array (json_object_get_member (group, "instances"), NULL, NULL) : NULL;
          if (!instances || !*name)
            continue;
          g_hash_table_add (list->group_names, g_strdup (name));
          if (json_object_get_boolean_member_with_default (group, "hidden", FALSE))
            g_hash_table_add (list->collapsed, g_strdup (name));
          for (guint i = 0; i < json_array_get_length (instances); ++i)
            {
              const gchar *id = mesh_json_require_string (json_array_get_element (instances, i), NULL, NULL);
              if (id && *id)
                g_hash_table_replace (list->groups_by_instance, g_strdup (id), g_strdup (name));
            }
        }
    }
  return source == list->group_file || save_groups (list, error);
}

static void
instance_changed (MeshInstance *instance, MeshInstanceList *list)
{
  g_signal_emit (list, signals[INSTANCE_CHANGED], 0, instance);
}

static MeshInstance *
load_instance (MeshInstanceList *list, const gchar *root, GError **error)
{
  g_autofree gchar *path = g_build_filename (root, "instance.cfg", NULL);
  g_autoptr (MeshSettings) local = mesh_ini_settings_new (path, error);
  if (!local)
    return NULL;
  mesh_settings_register_key (local, "InstanceType", g_variant_new_string ("Legacy"));
  g_autoptr (GVariant) type = mesh_settings_get (local, "InstanceType");
  if (list->provider.load)
    {
      g_autoptr (GError) provider_error = NULL;
      MeshInstance *instance = list->provider.load (setting_string (type), root, list->settings, local,
                                                    list->provider.data, &provider_error);
      if (instance)
        return instance;
      if (provider_error)
        {
          g_propagate_error (error, g_steal_pointer (&provider_error));
          return NULL;
        }
    }

  mesh_settings_register_key (local, "name", g_variant_new_string ("Unnamed Instance"));
  mesh_settings_register_key (local, "iconKey", g_variant_new_string ("default"));
  const gchar *fields[] = { "lastLaunchTime", "lastTimePlayed", "totalTimePlayed", "PackProvider",
                            "PackId", "PackSlug", "PackName", "PackUpdateUrl", NULL };
  for (const gchar *const *field = fields; *field; ++field)
    mesh_settings_register_key (local, *field, NULL);
  MeshInstanceSettings backend = mesh_settings_instance_backend (local);
  return mesh_null_instance_new (root, &backend);
}

typedef struct
{
  GHashTable *paths;
  GPtrArray *order;
} Discoveries;

static gboolean
discover_root (const gchar *root_path, Discoveries *found, GHashTable *identities, GError **error)
{
  g_autoptr (GFile) root = g_file_new_for_path (root_path);
  const gchar *attrs = "standard::name,standard::type,standard::is-symlink,id::file,access::can-read";
  g_autoptr (GFileEnumerator) entries = g_file_enumerate_children (root, attrs, G_FILE_QUERY_INFO_NONE, NULL, error);
  if (!entries)
    return FALSE;
  for (;;)
    {
      GFileInfo *info;
      GFile *folder;
      if (!g_file_enumerator_iterate (entries, &info, &folder, NULL, error))
        return FALSE;
      if (!folder)
        return TRUE;
      const gchar *name = g_file_info_get_name (info);
      if (g_file_info_get_file_type (info) != G_FILE_TYPE_DIRECTORY || g_str_equal (name, STAGING_ROOT) ||
          g_hash_table_contains (found->paths, name) ||
          (g_file_info_has_attribute (info, G_FILE_ATTRIBUTE_ACCESS_CAN_READ) &&
           !g_file_info_get_attribute_boolean (info, G_FILE_ATTRIBUTE_ACCESS_CAN_READ)))
        continue;
      const gchar *identity = g_file_info_get_attribute_string (info, G_FILE_ATTRIBUTE_ID_FILE);
      if (identity && g_hash_table_contains (identities, identity))
        continue;
      g_autoptr (GFile) config = g_file_get_child (folder, "instance.cfg");
      if (g_file_query_file_type (config, G_FILE_QUERY_INFO_NONE, NULL) != G_FILE_TYPE_REGULAR)
        continue;
      g_hash_table_insert (found->paths, g_strdup (name), g_file_get_path (folder));
      g_ptr_array_add (found->order, g_strdup (name));
      if (identity)
        g_hash_table_add (identities, g_strdup (identity));
    }
}

gboolean
mesh_instance_list_reload (MeshInstanceList *list, GError **error)
{
  g_autoptr (GHashTable) paths = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, g_free);
  g_autoptr (GPtrArray) order = g_ptr_array_new_with_free_func (g_free);
  g_autoptr (GHashTable) identities = string_set ();
  Discoveries found = { paths, order };
  for (guint i = 0; i < list->roots->len; ++i)
    {
      const gchar *path = list->roots->pdata[i];
      if (g_file_test (path, G_FILE_TEST_IS_DIR) && !discover_root (path, &found, identities, error))
        return FALSE;
    }
  g_autoptr (GError) group_error = NULL;
  if (!load_groups (list, &group_error))
    g_debug ("Cannot load instance groups: %s", group_error->message);
  GListModel *model = mesh_instance_list_model (list);
  g_autoptr (GHashTable) kept = string_set ();
  for (guint i = g_list_model_get_n_items (model); i > 0; --i)
    {
      g_autoptr (MeshInstance) current = g_list_model_get_item (model, i - 1);
      const gchar *id = mesh_instance_id (current);
      const gchar *path = g_hash_table_lookup (paths, id);
      if (path && g_strcmp0 (path, mesh_instance_root (current)) == 0)
        g_hash_table_add (kept, g_strdup (id));
      else
        {
          g_signal_handlers_disconnect_by_data (current, list);
          mesh_instance_invalidate (current);
          g_list_store_remove (list->model, i - 1);
        }
    }
  for (guint i = 0; i < order->len; ++i)
    {
      const gchar *id = order->pdata[i];
      if (g_hash_table_contains (kept, id))
        continue;
      g_autoptr (GError) load_error = NULL;
      g_autoptr (MeshInstance) instance = load_instance (list, g_hash_table_lookup (paths, id), &load_error);
      if (instance)
        {
          g_signal_connect_object (instance, "properties-changed", G_CALLBACK (instance_changed), list, G_CONNECT_DEFAULT);
          g_list_store_append (list->model, instance);
        }
      else if (load_error)
        g_debug ("Cannot load instance %s: %s", id, load_error->message);
    }
  g_signal_emit (list, signals[GROUPS_CHANGED], 0);
  g_signal_emit (list, signals[INSTANCES_CHANGED], 0);
  return TRUE;
}

gboolean
mesh_instance_list_save (MeshInstanceList *list, GError **error)
{
  GListModel *model = mesh_instance_list_model (list);
  for (guint i = 0; i < g_list_model_get_n_items (model); ++i)
    {
      g_autoptr (MeshInstance) instance = g_list_model_get_item (model, i);
      mesh_instance_save (instance);
    }
  return save_groups (list, error);
}

gint64
mesh_instance_list_total_playtime (MeshInstanceList *list)
{
  GListModel *model = mesh_instance_list_model (list);
  gint64 total = 0;
  for (guint i = 0; i < g_list_model_get_n_items (model); ++i)
    {
      g_autoptr (MeshInstance) instance = g_list_model_get_item (model, i);
      const gint64 played = mesh_instance_total_playtime (instance);
      if (played > G_MAXINT64 - total)
        return G_MAXINT64;
      total += played;
    }
  return total;
}

gchar **
mesh_instance_list_groups (MeshInstanceList *list)
{
  g_autoptr (GList) keys = g_list_sort (g_hash_table_get_keys (list->group_names), (GCompareFunc) g_strcmp0);
  gchar **groups = g_new0 (gchar *, g_list_length (keys) + 1);
  guint i = 0;
  for (const GList *key = keys; key; key = key->next)
    groups[i++] = g_strdup (key->data);
  return groups;
}

const gchar *
mesh_instance_list_group (MeshInstanceList *list, const gchar *id)
{
  return g_hash_table_lookup (list->groups_by_instance, id);
}

static void
assign_group (MeshInstanceList *list, const gchar *id, const gchar *group)
{
  if (group && *group)
    {
      g_hash_table_add (list->group_names, g_strdup (group));
      g_hash_table_replace (list->groups_by_instance, g_strdup (id), g_strdup (group));
    }
  else
    g_hash_table_remove (list->groups_by_instance, id);
}

gboolean
mesh_instance_list_set_group (MeshInstanceList *list, const gchar *id, const gchar *group, GError **error)
{
  g_autoptr (MeshInstance) instance = mesh_instance_list_find (list, id);
  if (!instance)
    {
      g_set_error (error, G_IO_ERROR, G_IO_ERROR_NOT_FOUND, "Unknown instance %s", id);
      return FALSE;
    }
  g_autofree gchar *old = g_strdup (mesh_instance_list_group (list, id));
  const gboolean had_group = group && g_hash_table_contains (list->group_names, group);
  assign_group (list, id, group);
  if (!save_groups (list, error))
    {
      assign_group (list, id, old);
      if (group && !had_group)
        g_hash_table_remove (list->group_names, group);
      return FALSE;
    }
  instance_changed (instance, list);
  g_signal_emit (list, signals[GROUPS_CHANGED], 0);
  return TRUE;
}

gboolean
mesh_instance_list_remove_group (MeshInstanceList *list, const gchar *group, GError **error)
{
  g_autoptr (GPtrArray) removed = g_ptr_array_new_with_free_func (g_free);
  GHashTableIter iter;
  gpointer key, value;
  g_hash_table_iter_init (&iter, list->groups_by_instance);
  while (g_hash_table_iter_next (&iter, &key, &value))
    if (g_strcmp0 (group, value) == 0)
      {
        g_ptr_array_add (removed, g_strdup (key));
        g_hash_table_iter_remove (&iter);
      }
  const gboolean present = g_hash_table_remove (list->group_names, group);
  const gboolean collapsed = g_hash_table_remove (list->collapsed, group);
  if (!save_groups (list, error))
    {
      if (present)
        g_hash_table_add (list->group_names, g_strdup (group));
      if (collapsed)
        g_hash_table_add (list->collapsed, g_strdup (group));
      for (guint i = 0; i < removed->len; ++i)
        assign_group (list, removed->pdata[i], group);
      return FALSE;
    }
  g_signal_emit (list, signals[GROUPS_CHANGED], 0);
  return TRUE;
}

gboolean
mesh_instance_list_is_group_collapsed (MeshInstanceList *list, const gchar *group)
{
  return g_hash_table_contains (list->collapsed, group);
}

static void
set_membership (GHashTable *set, const gchar *key, gboolean included)
{
  if (included)
    g_hash_table_add (set, g_strdup (key));
  else
    g_hash_table_remove (set, key);
}

gboolean
mesh_instance_list_set_group_collapsed (MeshInstanceList *list, const gchar *group, gboolean collapsed, GError **error)
{
  const gboolean previous = mesh_instance_list_is_group_collapsed (list, group);
  const gboolean known = g_hash_table_contains (list->group_names, group);
  if (collapsed && *group)
    g_hash_table_add (list->group_names, g_strdup (group));
  set_membership (list->collapsed, group, collapsed);
  if (!save_groups (list, error))
    {
      set_membership (list->collapsed, group, previous);
      set_membership (list->group_names, group, known);
      return FALSE;
    }
  g_signal_emit (list, signals[GROUPS_CHANGED], 0);
  return TRUE;
}

gboolean
mesh_instance_list_delete (MeshInstanceList *list, const gchar *id, GError **error)
{
  g_autoptr (MeshInstance) instance = mesh_instance_list_find (list, id);
  if (!instance || mesh_instance_is_running (instance) || mesh_instance_is_applying_pack_update (instance))
    {
      g_set_error (error, G_IO_ERROR, instance ? G_IO_ERROR_BUSY : G_IO_ERROR_NOT_FOUND,
                   "Instance %s is unavailable for deletion", id);
      return FALSE;
    }
  const gchar *root = mesh_instance_root (instance);
  if (!mesh_fs_remove (root, error))
    return FALSE;
  mesh_instance_shortcuts_remove (root);
  g_hash_table_remove (list->groups_by_instance, id);
  g_autoptr (GError) refresh_error = NULL;
  const gboolean saved = save_groups (list, error);
  if (!mesh_instance_list_reload (list, saved ? error : &refresh_error))
    return FALSE;
  return saved;
}

static gboolean
error_text (GError **error, GIOErrorEnum code, const gchar *message)
{
  g_set_error_literal (error, G_IO_ERROR, code, message);
  return FALSE;
}

static GFileType
entry_type (const gchar *path)
{
  g_autoptr (GFile) file = g_file_new_for_path (path);
  return g_file_query_file_type (file, G_FILE_QUERY_INFO_NOFOLLOW_SYMLINKS, NULL);
}

static gboolean
move_file (const gchar *source, const gchar *destination, GError **error)
{
  g_autoptr (GFile) from = g_file_new_for_path (source);
  g_autoptr (GFile) to = g_file_new_for_path (destination);
  return g_file_move (from, to, G_FILE_COPY_NO_FALLBACK_FOR_MOVE | G_FILE_COPY_NOFOLLOW_SYMLINKS,
                      NULL, NULL, NULL, error);
}

static gchar *
staging_parent_root (const gchar *staging)
{
  if (!staging || !*staging)
    return NULL;
  g_autofree gchar *absolute = mesh_fs_absolute (staging);
  g_autofree gchar *parent = g_path_get_dirname (absolute);
  g_autofree gchar *container = g_path_get_basename (parent);
  if (!g_str_equal (container, STAGING_ROOT) || entry_type (parent) != G_FILE_TYPE_DIRECTORY)
    return NULL;
  return g_path_get_dirname (parent);
}

static gchar *
staging_root (MeshInstanceList *list, const gchar *staging)
{
  g_autofree gchar *root = staging_parent_root (staging);
  if (!root)
    return NULL;
  return g_ptr_array_find_with_equal_func (list->roots, root, g_str_equal, NULL) ? g_steal_pointer (&root) : NULL;
}

gchar *
mesh_instance_list_prepare (MeshInstanceList *list, const gchar *target_root, GError **error)
{
  g_autofree gchar *root = target_root && *target_root ? mesh_fs_absolute (target_root) : g_strdup (list->primary);
  if (!root || !g_ptr_array_find_with_equal_func (list->roots, root, g_str_equal, NULL) ||
      !g_file_test (root, G_FILE_TEST_IS_DIR))
    {
      error_text (error, G_IO_ERROR_NOT_DIRECTORY, "Instance folder is unavailable");
      return NULL;
    }
  g_autofree gchar *container = g_build_filename (root, STAGING_ROOT, NULL);
  const GFileType kind = entry_type (container);
  if (kind == G_FILE_TYPE_UNKNOWN && !mesh_fs_ensure_directory (container, error))
    return NULL;
  if (entry_type (container) != G_FILE_TYPE_DIRECTORY)
    {
      error_text (error, G_IO_ERROR_NOT_DIRECTORY, "Instance staging area is unsafe");
      return NULL;
    }
  g_autofree gchar *uuid = g_uuid_string_random ();
  g_autofree gchar *staging = g_build_filename (container, uuid, NULL);
  g_autoptr (GFile) file = g_file_new_for_path (staging);
  return g_file_make_directory (file, NULL, error) ? g_steal_pointer (&staging) : NULL;
}

gboolean
mesh_instance_list_discard (MeshInstanceList *list, const gchar *staging, GError **error)
{
  g_autofree gchar *root = staging_root (list, staging);
  return root ? mesh_fs_remove (staging, error) : error_text (error, G_IO_ERROR_INVALID_ARGUMENT, "Invalid instance staging path");
}

static gboolean
id_used (MeshInstanceList *list, const gchar *id)
{
  for (guint i = 0; i < list->roots->len; ++i)
    {
      g_autofree gchar *candidate = g_build_filename (list->roots->pdata[i], id, NULL);
      if (g_file_test (candidate, G_FILE_TEST_EXISTS | G_FILE_TEST_IS_SYMLINK))
        return TRUE;
    }
  return FALSE;
}

static gchar *
available_id (MeshInstanceList *list, const gchar *name)
{
  g_autofree gchar *cleaned = mesh_fs_clean_filename (name ? name : "", '-');
  const gchar *base = !*cleaned || g_str_equal (cleaned, ".") || g_str_equal (cleaned, "..") ? "instance" : cleaned;
  for (guint suffix = 0; suffix <= 9000; ++suffix)
    {
      g_autofree gchar *id = suffix ? g_strdup_printf ("%s%u", base, suffix) : g_strdup (base);
      if (!id_used (list, id))
        return g_steal_pointer (&id);
    }
  return NULL;
}

gchar *
mesh_instance_list_commit (MeshInstanceList *list, const gchar *staging, const gchar *name, const gchar *group, GError **error)
{
  g_autofree gchar *root = staging_root (list, staging);
  if (!root || entry_type (staging) != G_FILE_TYPE_DIRECTORY)
    {
      error_text (error, G_IO_ERROR_INVALID_ARGUMENT, "Invalid instance staging path");
      return NULL;
    }
  g_autofree gchar *id = available_id (list, name);
  if (!id)
    {
      error_text (error, G_IO_ERROR_EXISTS, "No free name for the staged instance");
      return NULL;
    }
  g_autofree gchar *target = g_build_filename (root, id, NULL);
  if (!move_file (staging, target, error))
    return NULL;
  const gboolean known_group = group && g_hash_table_contains (list->group_names, group);
  g_autofree gchar *previous_group = g_strdup (mesh_instance_list_group (list, id));
  assign_group (list, id, group);
  g_autoptr (GError) followup = NULL;
  if (!save_groups (list, &followup))
    {
      if (move_file (target, staging, NULL))
        {
          assign_group (list, id, previous_group);
          if (group && !known_group)
            g_hash_table_remove (list->group_names, group);
          g_propagate_error (error, g_steal_pointer (&followup));
          return NULL;
        }
      g_warning ("Instance was committed but its group could not be saved: %s", followup->message);
      g_clear_error (&followup);
    }
  if (!mesh_instance_list_reload (list, &followup))
    g_warning ("Instance was committed but the list could not be refreshed: %s", followup->message);
  g_signal_emit (list, signals[INSTANCE_SELECTED], 0, id);
  return g_steal_pointer (&id);
}

typedef struct
{
  gchar *source;
  gchar *target;
  gchar *backup;
  gboolean placed;
} PackChange;

static void
change_free (gpointer data)
{
  PackChange *change = data;
  g_free (change->source);
  g_free (change->target);
  g_free (change->backup);
  g_free (change);
}

static void
plan_change (GPtrArray *changes, GHashTable *targets, const gchar *source, const gchar *target)
{
  if (!g_hash_table_add (targets, g_strdup (target)))
    return;
  PackChange *change = g_new0 (PackChange, 1);
  change->source = g_strdup (source);
  change->target = g_strdup (target);
  g_ptr_array_add (changes, change);
}

static gboolean
safe_target (const gchar *root, const gchar *path)
{
  g_autoptr (GFile) base = g_file_new_for_path (root);
  g_autoptr (GFile) target = g_file_new_for_path (path);
  g_autofree gchar *relative = g_file_get_relative_path (base, target);
  g_autofree gchar *normalized = mesh_pack_contents_normalize (relative);
  if (!normalized || !g_str_equal (relative, normalized))
    return FALSE;
  g_auto (GStrv) parts = g_strsplit (normalized, "/", -1);
  g_autofree gchar *cursor = g_strdup (root);
  for (gchar **part = parts; *part; ++part)
    {
      gchar *next = g_build_filename (cursor, *part, NULL);
      g_free (cursor);
      cursor = next;
      const GFileType type = entry_type (cursor);
      if (type != G_FILE_TYPE_UNKNOWN && type != (part[1] ? G_FILE_TYPE_DIRECTORY : G_FILE_TYPE_REGULAR))
        return FALSE;
    }
  return TRUE;
}

static gboolean
preserve_settings (const gchar *root, const gchar *staged_config, GError **error)
{
  g_autofree gchar *old_config = g_build_filename (root, "instance.cfg", NULL);
  g_autoptr (GHashTable) old = mesh_ini_read (old_config, error);
  if (!old)
    return FALSE;
  g_autoptr (GHashTable) incoming = mesh_ini_read (staged_config, error);
  if (!incoming)
    return FALSE;
  const gchar *fields[] = { "PackProvider", "PackId", "PackSlug", "PackName", "PackVersionId", "PackVersionLabel",
                            "PackIconUrl", "PackSourceUrl", "PackInstalledAt", "PackManifestSha512", NULL };
  for (const gchar *const *field = fields; *field; ++field)
    {
      const gchar *value = g_hash_table_lookup (incoming, *field);
      g_hash_table_replace (old, g_strdup (*field), g_strdup (value ? value : ""));
    }
  return mesh_ini_write (old, staged_config, error);
}

static gboolean
save_path (const gchar *relative)
{
  return g_ascii_strncasecmp (relative, "saves/", 6) == 0;
}

static gboolean
exclude_link (const gchar *relative, gpointer data)
{
  g_autofree gchar *path = g_build_filename (data, relative, NULL);
  return entry_type (path) == G_FILE_TYPE_SYMBOLIC_LINK;
}

static void
remove_path (GPtrArray *paths, const gchar *relative)
{
  for (guint i = paths->len; i > 0; --i)
    if (g_str_equal (paths->pdata[i - 1], relative))
      g_ptr_array_remove_index (paths, i - 1);
}

static gboolean
apply_changes (GPtrArray *changes, const gchar *staging, GError **error)
{
  g_autofree gchar *parent = g_path_get_dirname (staging);
  g_autofree gchar *backup = g_build_filename (parent, "pack-backup-XXXXXX", NULL);
  if (!g_mkdtemp (backup))
    {
      const gint code = errno;
      g_set_error (error, G_IO_ERROR, g_io_error_from_errno (code), "Cannot create pack backup: %s", g_strerror (code));
      return FALSE;
    }

  g_autoptr (GError) failure = NULL;
  guint position = 0;
  for (; position < changes->len; ++position)
    {
      PackChange *change = changes->pdata[position];
      if (!mesh_fs_ensure_parent (change->target, &failure))
        break;
      if (g_file_test (change->target, G_FILE_TEST_EXISTS | G_FILE_TEST_IS_SYMLINK))
        {
          g_autofree gchar *filename = g_strdup_printf ("%u", position);
          g_autofree gchar *saved = g_build_filename (backup, filename, NULL);
          if (!move_file (change->target, saved, &failure))
            break;
          change->backup = g_steal_pointer (&saved);
        }
      if (change->source)
        {
          if (!move_file (change->source, change->target, &failure))
            break;
          change->placed = TRUE;
        }
    }

  if (position == changes->len)
    {
      mesh_fs_remove (backup, NULL);
      return TRUE;
    }

  gboolean restored = TRUE;
  while (position < changes->len)
    {
      PackChange *change = changes->pdata[position];
      if (change->placed && !move_file (change->target, change->source, NULL))
        restored = FALSE;
      if (change->backup && !move_file (change->backup, change->target, NULL))
        restored = FALSE;
      if (position == 0)
        break;
      --position;
    }
  if (restored)
    {
      mesh_fs_remove (backup, NULL);
      g_propagate_prefixed_error (error, g_steal_pointer (&failure), "Pack update rolled back: ");
    }
  else
    g_set_error (error, G_IO_ERROR, G_IO_ERROR_FAILED, "%s. The update backup is in %s", failure->message, backup);
  return FALSE;
}

static gboolean
apply_pack (MeshInstanceList *list, const gchar *root, const gchar *game_root, const gchar *staging, GError **error)
{
  g_autoptr (GPtrArray) incoming = mesh_pack_contents_read (staging, error);
  if (!incoming)
    return FALSE;
  g_autoptr (GPtrArray) previous = mesh_pack_contents_read (root, NULL);
  g_autofree gchar *staged_config = g_build_filename (staging, "instance.cfg", NULL);
  if (!preserve_settings (root, staged_config, error))
    return FALSE;

  g_autofree gchar *game = g_build_filename (staging, ".minecraft", NULL);
  g_autoptr (GPtrArray) changes = g_ptr_array_new_with_free_func (change_free);
  g_autoptr (GHashTable) targets = string_set ();
  g_autoptr (GPtrArray) files = NULL;
  if (g_file_test (game, G_FILE_TEST_IS_DIR))
    {
      files = mesh_zip_collect_files (game, exclude_link, game, error);
      if (!files)
        return FALSE;
    }

  for (guint i = 0; files && i < files->len; ++i)
    {
      const gchar *relative = files->pdata[i];
      g_autofree gchar *source = g_build_filename (game, relative, NULL);
      g_autofree gchar *target = g_build_filename (game_root, relative, NULL);
      if (save_path (relative) && g_file_test (target, G_FILE_TEST_EXISTS))
        {
          remove_path (incoming, relative);
          continue;
        }
      g_autofree gchar *canonical = mesh_pack_contents_canonical (relative);
      g_autofree gchar *disabled = g_strconcat (canonical, ".disabled", NULL);
      if (previous && (g_ptr_array_find_with_equal_func (previous, canonical, g_str_equal, NULL) ||
                       g_ptr_array_find_with_equal_func (previous, disabled, g_str_equal, NULL)))
        {
          g_autofree gchar *enabled_file = g_build_filename (game_root, canonical, NULL);
          g_autofree gchar *disabled_file = g_build_filename (game_root, disabled, NULL);
          const gboolean was_enabled = g_file_test (enabled_file, G_FILE_TEST_EXISTS);
          const gboolean was_disabled = g_file_test (disabled_file, G_FILE_TEST_EXISTS);
          if (was_enabled != was_disabled)
            {
              const gchar *retained = was_enabled ? canonical : disabled;
              if (!g_str_equal (retained, relative))
                {
                  g_free (target);
                  target = g_build_filename (game_root, retained, NULL);
                  remove_path (incoming, relative);
                  g_ptr_array_add (incoming, g_strdup (retained));
                }
            }
        }
      plan_change (changes, targets, source, target);
    }

  if (!mesh_pack_contents_write (staging, incoming, error))
    return FALSE;
  g_autoptr (GPtrArray) stale = mesh_pack_contents_stale (previous, incoming);
  for (guint i = 0; i < stale->len; ++i)
    {
      const gchar *relative = stale->pdata[i];
      g_autofree gchar *target = g_build_filename (game_root, relative, NULL);
      if (save_path (relative) || !g_file_test (target, G_FILE_TEST_EXISTS))
        continue;
      plan_change (changes, targets, NULL, target);
      if (list->provider.find_sidecar)
        {
          g_autofree gchar *sidecar = list->provider.find_sidecar (target, list->provider.data);
          if (sidecar && *sidecar)
            plan_change (changes, targets, NULL, sidecar);
        }
    }

  const gchar *metadata[] = { "mmc-pack.json", "instance.cfg", "pack-contents.json", NULL };
  for (const gchar *const *name = metadata; *name; ++name)
    {
      g_autofree gchar *source = g_build_filename (staging, *name, NULL);
      g_autofree gchar *target = g_build_filename (root, *name, NULL);
      if (entry_type (source) != G_FILE_TYPE_REGULAR)
        {
          g_set_error (error, G_IO_ERROR, G_IO_ERROR_NOT_FOUND, "Staged modpack is missing %s", *name);
          return FALSE;
        }
      plan_change (changes, targets, source, target);
    }
  for (guint i = 0; i < changes->len; ++i)
    {
      const PackChange *change = changes->pdata[i];
      if (!safe_target (root, change->target))
        {
          g_set_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_FILENAME, "Cannot safely replace %s", change->target);
          return FALSE;
        }
    }
  return apply_changes (changes, staging, error);
}

typedef struct
{
  gchar *staging;
  gchar *name;
  gchar *group;
  gchar *id;
  gchar *instance_path;
  gchar *game_path;
  MeshInstance *update;
  MeshInstanceTask *child;
  guint retry;
} StagingJob;

static void
staging_job_free (gpointer data)
{
  StagingJob *job = data;
  g_free (job->staging);
  g_free (job->name);
  g_free (job->group);
  g_free (job->id);
  g_free (job->instance_path);
  g_free (job->game_path);
  g_clear_object (&job->update);
  g_clear_object (&job->child);
  g_free (job);
}

static void
discard_staging (StagingJob *job)
{
  /* The job owns this staging directory even if the configured instance roots change. */
  g_autofree gchar *root = staging_parent_root (job->staging);
  if (!root)
    return;
  g_autoptr (GError) error = NULL;
  if (!mesh_fs_remove (job->staging, &error))
    g_debug ("Cannot discard instance staging: %s", error->message);
}

static void
commit_pack (GTask *work, gpointer source, gpointer data, GCancellable *cancellable)
{
  (void) cancellable;
  StagingJob *job = data;
  g_autoptr (GError) error = NULL;
  if (apply_pack (MESH_INSTANCE_LIST (source), job->instance_path, job->game_path, job->staging, &error))
    g_task_return_boolean (work, TRUE);
  else
    g_task_return_error (work, g_steal_pointer (&error));
}

static void
pack_finished (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (GTask) task = data;
  MeshInstanceList *list = MESH_INSTANCE_LIST (source);
  StagingJob *job = g_task_get_task_data (task);
  g_autoptr (GError) error = NULL;
  const gboolean committed = g_task_propagate_boolean (G_TASK (result), &error);
  discard_staging (job);
  if (committed)
    {
      g_autoptr (GError) settings_error = NULL;
      if (!mesh_instance_reload (job->update, &settings_error))
        g_warning ("Cannot reload updated instance settings: %s", settings_error->message);
      if (list->provider.reload_profile)
        list->provider.reload_profile (job->update, list->provider.data);
    }
  mesh_instance_set_applying_pack_update (job->update, FALSE);
  if (committed)
    g_task_return_pointer (task, g_strdup (job->id), g_free);
  else
    g_task_return_error (task, g_steal_pointer (&error));
}

static gboolean
retry_commit (gpointer data)
{
  GTask *task = data;
  MeshInstanceList *list = g_task_get_source_object (task);
  StagingJob *job = g_task_get_task_data (task);
  if (g_task_return_error_if_cancelled (task))
    {
      discard_staging (job);
      return G_SOURCE_REMOVE;
    }
  g_autoptr (GError) error = NULL;
  gchar *id = mesh_instance_list_commit (list, job->staging, job->name, job->group, &error);
  if (id)
    g_task_return_pointer (task, id, g_free);
  else if (job->retry < 16 && !g_error_matches (error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT))
    {
      const guint wait_ms = job->retry * 500;
      job->retry *= 2;
      g_autoptr (GSource) source = g_timeout_source_new (wait_ms);
      g_source_set_callback (source, retry_commit, g_object_ref (task), g_object_unref);
      g_source_attach (source, g_task_get_context (task));
    }
  else
    {
      discard_staging (job);
      g_task_return_error (task, g_steal_pointer (&error));
    }
  return G_SOURCE_REMOVE;
}

static void
staged (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (GTask) task = data;
  MeshInstanceList *list = g_task_get_source_object (task);
  StagingJob *job = g_task_get_task_data (task);
  g_autoptr (GError) error = NULL;
  if (!mesh_instance_task_run_finish (MESH_INSTANCE_TASK (source), result, &error))
    {
      discard_staging (job);
      g_task_return_error (task, g_steal_pointer (&error));
      return;
    }
  if (g_task_return_error_if_cancelled (task))
    {
      discard_staging (job);
      return;
    }
  if (!job->update)
    {
      retry_commit (task);
      return;
    }

  g_autoptr (MeshInstance) current = mesh_instance_list_find (list, job->id);
  if (current != job->update || mesh_instance_is_running (current) || mesh_instance_is_applying_pack_update (current))
    {
      discard_staging (job);
      g_task_return_new_error (task, G_IO_ERROR, G_IO_ERROR_BUSY, "The instance is no longer available for an update");
      return;
    }
  mesh_instance_set_applying_pack_update (current, TRUE);
  g_autoptr (GTask) work = g_task_new (list, NULL, pack_finished, g_object_ref (task));
  g_task_set_source_tag (work, staged);
  g_task_set_task_data (work, job, NULL);
  g_task_run_in_thread (work, commit_pack);
}

void
mesh_instance_list_run_async (MeshInstanceList *list, MeshInstanceTask *child, GCancellable *cancellable, GAsyncReadyCallback callback, gpointer data)
{
  g_autoptr (GTask) task = g_task_new (list, cancellable, callback, data);
  g_task_set_source_tag (task, mesh_instance_list_run_async);
  g_task_set_check_cancellable (task, FALSE);
  if (g_task_return_error_if_cancelled (task))
    return;

  StagingJob *job = g_new0 (StagingJob, 1);
  g_task_set_task_data (task, job, staging_job_free);
  const MeshInstanceTaskOptions *options = mesh_instance_task_options (child);
  job->child = g_object_ref (child);
  job->name = g_strdup (options->name);
  job->group = g_strdup (options->group);
  job->retry = 1;
  g_autofree gchar *target = NULL;
  if (options->override_instance && *options->override_instance)
    {
      job->id = g_strdup (options->override_instance);
      job->update = mesh_instance_list_find (list, job->id);
      if (!job->update || !list->provider.can_update ||
          !list->provider.can_update (job->update, list->provider.data) ||
          mesh_instance_is_running (job->update) || mesh_instance_is_applying_pack_update (job->update))
        {
          g_task_return_new_error (task, G_IO_ERROR, G_IO_ERROR_BUSY, "The instance is unavailable for an update");
          return;
        }
      job->instance_path = g_strdup (mesh_instance_root (job->update));
      job->game_path = g_strdup (mesh_instance_path (job->update, MESH_INSTANCE_GAME_ROOT));
      if (!job->game_path)
        {
          g_task_return_new_error (task, G_IO_ERROR, G_IO_ERROR_NOT_DIRECTORY, "The instance game folder is unavailable");
          return;
        }
      target = g_path_get_dirname (job->instance_path);
    }
  else
    target = g_strdup (options->target_directory);

  g_autoptr (GError) error = NULL;
  job->staging = mesh_instance_list_prepare (list, target, &error);
  if (!job->staging)
    {
      g_task_return_error (task, g_steal_pointer (&error));
      return;
    }
  MeshInstanceTaskOptions staged_options = *options;
  staged_options.staging_path = job->staging;
  mesh_instance_task_configure (child, &staged_options);
  mesh_instance_task_run_async (child, cancellable, staged, g_object_ref (task));
}

gchar *
mesh_instance_list_run_finish (MeshInstanceList *list, GAsyncResult *result, GError **error)
{
  g_return_val_if_fail (g_task_is_valid (result, list), NULL);
  return g_task_propagate_pointer (G_TASK (result), error);
}
