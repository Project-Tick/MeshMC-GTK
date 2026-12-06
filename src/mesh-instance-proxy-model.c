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

#include "mesh-instance-view-api.h"

typedef struct
{
  MeshInstance *instance;
  const gchar *group;
  gchar *sort_key;
  gint64 last_launch;
} InstanceSortKey;

static void
sort_key_free (gpointer data)
{
  InstanceSortKey *key = data;
  g_object_unref (key->instance);
  g_free (key->sort_key);
  g_free (key);
}

static gint
compare_instances (gconstpointer a, gconstpointer b, gpointer data)
{
  const InstanceSortKey *left = *(InstanceSortKey *const *) a;
  const InstanceSortKey *right = *(InstanceSortKey *const *) b;
  gint group = g_utf8_collate (left->group, right->group);
  if (group)
    return group;
  group = g_strcmp0 (left->group, right->group);
  if (group)
    return group;
  if (GPOINTER_TO_INT (data) && left->last_launch != right->last_launch)
    return left->last_launch > right->last_launch ? -1 : 1;
  gint name = strcmp (left->sort_key, right->sort_key);
  return name ? name : g_strcmp0 (mesh_instance_id (left->instance), mesh_instance_id (right->instance));
}

GPtrArray *
mesh_instance_proxy_model_sorted (MeshInstanceList *list, gboolean last_launch)
{
  GListModel *model = mesh_instance_list_model (list);
  g_autoptr (GPtrArray) keys = g_ptr_array_new_with_free_func (sort_key_free);
  const guint count = g_list_model_get_n_items (model);
  for (guint i = 0; i < count; ++i)
    {
      InstanceSortKey *key = g_new0 (InstanceSortKey, 1);
      key->instance = g_list_model_get_item (model, i);
      key->group = mesh_instance_list_group (list, mesh_instance_id (key->instance));
      if (!key->group)
        key->group = "";
      g_autofree gchar *name = mesh_instance_name (key->instance);
      g_autofree gchar *folded = g_utf8_casefold (name ? name : "", -1);
      key->sort_key = g_utf8_collate_key_for_filename (folded, -1);
      key->last_launch = mesh_instance_last_launch (key->instance);
      g_ptr_array_add (keys, key);
    }
  g_ptr_array_sort_with_data (keys, compare_instances, GINT_TO_POINTER (last_launch));

  GPtrArray *ordered = g_ptr_array_new_with_free_func (g_object_unref);
  for (guint i = 0; i < keys->len; ++i)
    g_ptr_array_add (ordered, g_object_ref (((InstanceSortKey *) keys->pdata[i])->instance));
  return ordered;
}
