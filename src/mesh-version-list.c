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

#include "mesh-version-list.h"
#include "mesh-strings.h"

struct _MeshMetaVersionList
{
  MeshVersionList parent;
  MeshMetaEntity *entity;
  GHashTable *lookup;
  gchar *uid;
  gchar *name;
  gboolean merging;
};

enum
{
  PROP_NONE,
  PROP_UID,
  PROP_NAME,
  N_PROPERTIES
};
static GParamSpec *properties[N_PROPERTIES];
static guint name_changed;
G_DEFINE_TYPE (MeshMetaVersionList, mesh_meta_version_list, MESH_TYPE_VERSION_LIST)

static void
finalize (GObject *object)
{
  MeshMetaVersionList *list = MESH_META_VERSION_LIST (object);
  g_clear_object (&list->entity);
  g_hash_table_unref (list->lookup);
  g_free (list->uid);
  g_free (list->name);
  G_OBJECT_CLASS (mesh_meta_version_list_parent_class)->finalize (object);
}

static MeshBaseVersion *
recommended (MeshVersionList *list)
{
  GListModel *model = mesh_version_list_model (list);
  const guint length = g_list_model_get_n_items (model);
  g_autoptr (MeshMetaVersion) best = NULL;
  for (guint i = 0; i < length; ++i)
    {
      g_autoptr (MeshMetaVersion) item = g_list_model_get_item (model, i);
      const gboolean release = g_str_equal (mesh_base_version_type_name (MESH_BASE_VERSION (item)), "release");
      const gboolean best_release = best && g_str_equal (mesh_base_version_type_name (MESH_BASE_VERSION (best)), "release");
      if (!best || (release && !best_release) ||
          (release == best_release && mesh_meta_version_released (item) > mesh_meta_version_released (best)))
        g_set_object (&best, item);
    }
  return best ? MESH_BASE_VERSION (g_steal_pointer (&best)) : NULL;
}

static void
loaded (GObject *source, GAsyncResult *response, gpointer data)
{
  g_autoptr (GTask) task = data;
  g_autoptr (GError) error = NULL;
  if (mesh_meta_entity_load_finish (MESH_META_ENTITY (source), response, &error))
    g_task_return_boolean (task, TRUE);
  else
    g_task_return_error (task, g_steal_pointer (&error));
}

static void
load (MeshVersionList *base, GCancellable *cancel, GAsyncReadyCallback callback, gpointer data)
{
  MeshMetaVersionList *list = MESH_META_VERSION_LIST (base);
  GTask *task = g_task_new (base, cancel, callback, data);
  g_task_set_source_tag (task, load);
  mesh_meta_entity_load_async (list->entity, MESH_NET_ONLINE, cancel, loaded, task);
}

static gboolean
load_finish (MeshVersionList *base, GAsyncResult *result, GError **error)
{
  g_return_val_if_fail (g_task_is_valid (result, base), FALSE);
  return g_task_propagate_boolean (G_TASK (result), error);
}

static void
get_property (GObject *object, guint property, GValue *value, GParamSpec *spec)
{
  MeshMetaVersionList *list = MESH_META_VERSION_LIST (object);
  switch (property)
    {
    case PROP_UID:
      g_value_set_string (value, mesh_meta_version_list_uid (list));
      break;
    case PROP_NAME:
      g_value_set_string (value, mesh_meta_version_list_name (list));
      break;
    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (object, property, spec);
      break;
    }
}

static void
mesh_meta_version_list_class_init (MeshMetaVersionListClass *klass)
{
  GObjectClass *object = G_OBJECT_CLASS (klass);
  object->finalize = finalize;
  object->get_property = get_property;
  properties[PROP_UID] = g_param_spec_string ("uid", NULL, NULL, NULL, G_PARAM_READABLE | G_PARAM_STATIC_STRINGS);
  properties[PROP_NAME] = g_param_spec_string ("name", NULL, NULL, NULL, G_PARAM_READABLE | G_PARAM_STATIC_STRINGS);
  g_object_class_install_properties (object, N_PROPERTIES, properties);
  MeshVersionListClass *list = MESH_VERSION_LIST_CLASS (klass);
  list->load_async = load;
  list->load_finish = load_finish;
  list->get_recommended = recommended;
  name_changed = g_signal_new ("name-changed", G_TYPE_FROM_CLASS (klass), G_SIGNAL_RUN_LAST,
                               0, NULL, NULL, NULL, G_TYPE_NONE, 1, G_TYPE_STRING);
}
static void
mesh_meta_version_list_init (MeshMetaVersionList *list)
{
  list->lookup = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, g_object_unref);
}

static gint
compare_versions (MeshBaseVersion *a, MeshBaseVersion *b, gpointer unused)
{
  (void) unused;
  const gint64 ta = mesh_meta_version_released (MESH_META_VERSION (a));
  const gint64 tb = mesh_meta_version_released (MESH_META_VERSION (b));
  return ta == tb ? mesh_base_version_compare (a, b) : (ta > tb ? 1 : -1);
}

static gint
newest_first (gconstpointer a, gconstpointer b)
{
  return -compare_versions (*(MeshBaseVersion *const *) a, *(MeshBaseVersion *const *) b, NULL);
}

static void
version_changed (MeshMetaVersion *changed, MeshMetaVersionList *list)
{
  if (list->merging)
    return;
  MeshVersionList *base = MESH_VERSION_LIST (list);
  GListModel *model = mesh_version_list_model (base);
  g_autoptr (GPtrArray) rows = g_ptr_array_new_with_free_func (g_object_unref);
  gboolean listed = FALSE;
  const guint length = g_list_model_get_n_items (model);
  for (guint i = 0; i < length; ++i)
    {
      MeshMetaVersion *row = g_list_model_get_item (model, i);
      listed |= row == changed;
      g_ptr_array_add (rows, row);
    }
  if (listed)
    {
      g_ptr_array_sort (rows, newest_first);
      mesh_version_list_replace (base, rows);
    }
}

static gboolean
parse (GObject *owner, JsonObject *root, gboolean apply, GError **error)
{
  MeshMetaVersionList *list = MESH_META_VERSION_LIST (owner);
  const gchar *uid = mesh_json_require_string (json_object_get_member (root, "uid"), "uid", error);
  if (!uid)
    return FALSE;
  if (!g_str_equal (uid, list->uid))
    {
      g_set_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "Metadata package UID %s does not match %s", uid, list->uid);
      return FALSE;
    }
  g_autoptr (GPtrArray) infos = mesh_meta_json_versions (root, error);
  if (!infos)
    return FALSE;
  if (!apply)
    return TRUE;
  const gchar *name = mesh_json_require_string (json_object_get_member (root, "name"), "name", NULL);
  mesh_meta_version_list_set_package (list, name, mesh_meta_entity_sha256 (list->entity));
  g_autoptr (GPtrArray) versions = g_ptr_array_new_with_free_func (g_object_unref);
  list->merging = TRUE;
  for (guint i = 0; i < infos->len; ++i)
    {
      const MeshMetaVersionInfo *info = infos->pdata[i];
      MeshMetaVersion *version = mesh_meta_version_list_get (list, info->version);
      mesh_meta_version_apply_listing (version, info);
      g_ptr_array_add (versions, version);
    }
  list->merging = FALSE;
  g_ptr_array_sort (versions, newest_first);
  mesh_version_list_replace (MESH_VERSION_LIST (list), versions);
  return TRUE;
}

MeshMetaVersionList *
mesh_meta_version_list_new (MeshMetaSource *source, MeshMetaEntity *parent, const gchar *uid)
{
  if (!mesh_meta_valid_segment (uid))
    return NULL;
  MeshMetaVersionList *list = g_object_new (MESH_TYPE_META_VERSION_LIST, NULL);
  list->uid = g_strdup (uid);
  g_autofree gchar *filename = g_strconcat (uid, "/index.json", NULL);
  list->entity = mesh_meta_entity_new (source, parent, filename, G_OBJECT (list), parse);
  return list;
}
MeshMetaEntity *
mesh_meta_version_list_entity (MeshMetaVersionList *list)
{
  return list->entity;
}
const gchar *
mesh_meta_version_list_uid (MeshMetaVersionList *list)
{
  return list->uid;
}
const gchar *
mesh_meta_version_list_name (MeshMetaVersionList *list)
{
  return list->name && *list->name ? list->name : list->uid;
}
void
mesh_meta_version_list_set_package (MeshMetaVersionList *list, const gchar *name, const gchar *sha256)
{
  mesh_meta_entity_set_sha256 (list->entity, sha256);
  if (mesh_strings_set (&list->name, name))
    {
      g_object_notify_by_pspec (G_OBJECT (list), properties[PROP_NAME]);
      g_signal_emit (list, name_changed, 0, mesh_meta_version_list_name (list));
    }
}
MeshMetaVersion *
mesh_meta_version_list_get (MeshMetaVersionList *list, const gchar *version)
{
  /* index.json belongs to the package and is never also a version document. */
  if (!mesh_meta_valid_segment (version) || g_ascii_strcasecmp (version, "index") == 0)
    return NULL;
  MeshMetaVersion *item = g_hash_table_lookup (list->lookup, version);
  if (!item)
    {
      item = mesh_meta_version_new (mesh_meta_entity_source (list->entity), list->entity, list->uid, version);
      g_hash_table_insert (list->lookup, g_strdup (version), item);
      g_signal_connect_object (item, "metadata-changed", G_CALLBACK (version_changed), list, G_CONNECT_DEFAULT);
    }
  return g_object_ref (item);
}

static GVariant *
field (MeshBaseVersion *row, MeshVersionField field, gpointer unused)
{
  (void) unused;
  MeshMetaVersion *version = MESH_META_VERSION (row);
  switch (field)
    {
    case MESH_VERSION_NAME:
    case MESH_VERSION_ID:
      return g_variant_new_string (mesh_base_version_descriptor (row));
    case MESH_VERSION_PARENT:
      {
        GPtrArray *requires = mesh_meta_version_requires (version);
        for (guint i = 0; requires && i < requires->len; ++i)
          {
            const MeshMetaRequirement *dep = requires->pdata[i];
            if (g_str_equal (dep->uid, "net.minecraft") && dep->equals && *dep->equals)
              return g_variant_new_string (dep->equals);
          }
        return NULL;
      }
    case MESH_VERSION_TIME:
      return g_variant_new_int64 (mesh_meta_version_released (version));
    case MESH_VERSION_RECOMMENDED:
      return g_variant_new_boolean (mesh_meta_version_recommended (version));
    default:
      return NULL;
    }
}
MeshVersionProxy *
mesh_meta_version_list_proxy (MeshMetaVersionList *list)
{
  const guint64 fields = MESH_VERSION_FIELD_MASK (MESH_VERSION_NAME) | MESH_VERSION_FIELD_MASK (MESH_VERSION_ID) |
                         MESH_VERSION_FIELD_MASK (MESH_VERSION_PARENT) | MESH_VERSION_FIELD_MASK (MESH_VERSION_TYPE) |
                         MESH_VERSION_FIELD_MASK (MESH_VERSION_TIME) | MESH_VERSION_FIELD_MASK (MESH_VERSION_RECOMMENDED);
  MeshVersionProxy *proxy = mesh_version_proxy_new (fields, field, compare_versions, NULL, NULL);
  mesh_version_proxy_set_source (proxy, mesh_version_list_model (MESH_VERSION_LIST (list)));
  return proxy;
}
