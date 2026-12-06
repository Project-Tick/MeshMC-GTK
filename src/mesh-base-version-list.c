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

#include "mesh-base-version-list.h"

G_DEFINE_ABSTRACT_TYPE (MeshBaseVersion, mesh_base_version, G_TYPE_OBJECT)

static gint
default_compare (MeshBaseVersion *version, MeshBaseVersion *other)
{
  return g_strcmp0 (mesh_base_version_name (version), mesh_base_version_name (other));
}

static void
mesh_base_version_class_init (MeshBaseVersionClass *klass)
{
  klass->compare = default_compare;
}

static void
mesh_base_version_init (MeshBaseVersion *version)
{
  (void) version;
}

const gchar *
mesh_base_version_descriptor (MeshBaseVersion *version)
{
  return MESH_BASE_VERSION_GET_CLASS (version)->descriptor (version);
}

const gchar *
mesh_base_version_name (MeshBaseVersion *version)
{
  return MESH_BASE_VERSION_GET_CLASS (version)->name (version);
}

const gchar *
mesh_base_version_type_name (MeshBaseVersion *version)
{
  return MESH_BASE_VERSION_GET_CLASS (version)->type_name (version);
}

gint
mesh_base_version_compare (MeshBaseVersion *version, MeshBaseVersion *other)
{
  return MESH_BASE_VERSION_GET_CLASS (version)->compare (version, other);
}

typedef struct
{
  GListStore *versions;
  gboolean loaded;
} MeshVersionListPrivate;

G_DEFINE_ABSTRACT_TYPE_WITH_PRIVATE (MeshVersionList, mesh_version_list, G_TYPE_OBJECT)

static void
mesh_version_list_finalize (GObject *object)
{
  MeshVersionListPrivate *data = mesh_version_list_get_instance_private (MESH_VERSION_LIST (object));
  g_object_unref (data->versions);
  G_OBJECT_CLASS (mesh_version_list_parent_class)->finalize (object);
}

static MeshBaseVersion *
first_version (MeshVersionList *list)
{
  return g_list_model_get_item (mesh_version_list_model (list), 0);
}

static gint
sort_versions (gconstpointer a, gconstpointer b, gpointer unused)
{
  (void) unused;
  return mesh_base_version_compare (MESH_BASE_VERSION ((gpointer) a), MESH_BASE_VERSION ((gpointer) b));
}

static void
default_sort (MeshVersionList *list)
{
  MeshVersionListPrivate *data = mesh_version_list_get_instance_private (list);
  g_list_store_sort (data->versions, sort_versions, NULL);
}

static void
mesh_version_list_class_init (MeshVersionListClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = mesh_version_list_finalize;
  klass->get_recommended = first_version;
  klass->sort = default_sort;
}

static void
mesh_version_list_init (MeshVersionList *list)
{
  MeshVersionListPrivate *data = mesh_version_list_get_instance_private (list);
  data->versions = g_list_store_new (MESH_TYPE_BASE_VERSION);
}

void
mesh_version_list_load_async (MeshVersionList *list, GCancellable *cancellable, GAsyncReadyCallback callback, gpointer data)
{
  MESH_VERSION_LIST_GET_CLASS (list)->load_async (list, cancellable, callback, data);
}

gboolean
mesh_version_list_load_finish (MeshVersionList *list, GAsyncResult *result, GError **error)
{
  return MESH_VERSION_LIST_GET_CLASS (list)->load_finish (list, result, error);
}

gboolean
mesh_version_list_is_loaded (MeshVersionList *list)
{
  const MeshVersionListPrivate *data = mesh_version_list_get_instance_private (list);
  return data->loaded;
}

GListModel *
mesh_version_list_model (MeshVersionList *list)
{
  const MeshVersionListPrivate *data = mesh_version_list_get_instance_private (list);
  return G_LIST_MODEL (data->versions);
}

MeshBaseVersion *
mesh_version_list_find (MeshVersionList *list, const gchar *descriptor)
{
  GListModel *model = mesh_version_list_model (list);
  const guint length = g_list_model_get_n_items (model);
  for (guint i = 0; i < length; ++i)
    {
      g_autoptr (MeshBaseVersion) version = g_list_model_get_item (model, i);
      if (g_strcmp0 (mesh_base_version_descriptor (version), descriptor) == 0)
        return g_steal_pointer (&version);
    }
  return NULL;
}

MeshBaseVersion *
mesh_version_list_get_recommended (MeshVersionList *list)
{
  return MESH_VERSION_LIST_GET_CLASS (list)->get_recommended (list);
}

void
mesh_version_list_replace (MeshVersionList *list, GPtrArray *versions)
{
  MeshVersionListPrivate *data = mesh_version_list_get_instance_private (list);
  const guint length = g_list_model_get_n_items (G_LIST_MODEL (data->versions));
  data->loaded = TRUE;
  g_list_store_splice (data->versions, 0, length, versions->pdata, versions->len);
}

void
mesh_version_list_sort (MeshVersionList *list)
{
  MESH_VERSION_LIST_GET_CLASS (list)->sort (list);
}
