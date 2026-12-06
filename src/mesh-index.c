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

#include "mesh-index.h"
#include "mesh-json-format.h"

struct _MeshMetaIndex
{
  GObject parent;
  MeshMetaEntity *entity;
  GListStore *packages;
  GHashTable *lookup;
};
G_DEFINE_TYPE (MeshMetaIndex, mesh_meta_index, G_TYPE_OBJECT)

static void
finalize (GObject *object)
{
  MeshMetaIndex *index = MESH_META_INDEX (object);
  g_clear_object (&index->packages);
  g_hash_table_unref (index->lookup);
  g_clear_object (&index->entity);
  G_OBJECT_CLASS (mesh_meta_index_parent_class)->finalize (object);
}
static void
mesh_meta_index_class_init (MeshMetaIndexClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = finalize;
}
static void
mesh_meta_index_init (MeshMetaIndex *index)
{
  index->packages = g_list_store_new (MESH_TYPE_META_VERSION_LIST);
  index->lookup = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, g_object_unref);
}

static gboolean
parse (GObject *owner, JsonObject *root, gboolean apply, GError **error)
{
  MeshMetaIndex *index = MESH_META_INDEX (owner);
  g_autoptr (GPtrArray) entries = mesh_meta_json_packages (root, error);
  if (!entries)
    return FALSE;
  if (!apply)
    return TRUE;
  for (guint i = 0; i < entries->len; ++i)
    {
      const MeshMetaPackageInfo *info = entries->pdata[i];
      g_autoptr (MeshMetaVersionList) list = mesh_meta_index_get (index, info->uid);
      mesh_meta_version_list_set_package (list, info->name, info->sha256);
      if (!g_list_store_find (index->packages, list, NULL))
        g_list_store_append (index->packages, list);
    }
  return TRUE;
}

MeshMetaIndex *
mesh_meta_index_new (MeshMetaSource *source)
{
  MeshMetaIndex *index = g_object_new (MESH_TYPE_META_INDEX, NULL);
  index->entity = mesh_meta_entity_new (source, NULL, "index.json", G_OBJECT (index), parse);
  return index;
}

MeshMetaEntity *
mesh_meta_index_entity (MeshMetaIndex *index)
{
  return index->entity;
}
GListModel *
mesh_meta_index_packages (MeshMetaIndex *index)
{
  return G_LIST_MODEL (index->packages);
}
gboolean
mesh_meta_index_has_uid (MeshMetaIndex *index, const gchar *uid)
{
  return uid && g_hash_table_contains (index->lookup, uid);
}
MeshMetaVersionList *
mesh_meta_index_get (MeshMetaIndex *index, const gchar *uid)
{
  if (!mesh_meta_valid_segment (uid))
    return NULL;
  MeshMetaVersionList *list = g_hash_table_lookup (index->lookup, uid);
  if (!list)
    {
      list = mesh_meta_version_list_new (mesh_meta_entity_source (index->entity), index->entity, uid);
      g_hash_table_insert (index->lookup, g_strdup (uid), list);
    }
  return g_object_ref (list);
}
MeshMetaVersion *
mesh_meta_index_get_version (MeshMetaIndex *index, const gchar *uid, const gchar *version)
{
  g_autoptr (MeshMetaVersionList) list = mesh_meta_index_get (index, uid);
  return list ? mesh_meta_version_list_get (list, version) : NULL;
}
