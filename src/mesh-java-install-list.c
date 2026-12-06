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

#include "mesh-java-install-list.h"
#include "mesh-java-utils.h"

struct _MeshJavaInstallList
{
  MeshVersionList parent;
  MeshSettings *settings;
  gchar *jar;
  gchar *directory;
  GPtrArray *waiting;
};

static guint progress_signal;

G_DEFINE_TYPE (MeshJavaInstallList, mesh_java_install_list, MESH_TYPE_VERSION_LIST)

static void
mesh_java_install_list_finalize (GObject *object)
{
  MeshJavaInstallList *list = MESH_JAVA_INSTALL_LIST (object);
  g_clear_object (&list->settings);
  g_free (list->jar);
  g_free (list->directory);
  g_clear_pointer (&list->waiting, g_ptr_array_unref);
  G_OBJECT_CLASS (mesh_java_install_list_parent_class)->finalize (object);
}

static gint
sort_installations (gconstpointer a, gconstpointer b)
{
  return mesh_java_install_compare (*(MeshBaseVersion *const *) b, *(MeshBaseVersion *const *) a, NULL);
}

static void
publish_versions (MeshVersionList *list, GPtrArray *versions)
{
  g_ptr_array_sort (versions, sort_installations);
  for (guint i = 0; i < versions->len; ++i)
    mesh_java_install_set_recommended (versions->pdata[i], i == 0);
  mesh_version_list_replace (list, versions);
}

static void
sort (MeshVersionList *base)
{
  GListModel *model = mesh_version_list_model (base);
  const guint count = g_list_model_get_n_items (model);
  g_autoptr (GPtrArray) versions = g_ptr_array_new_with_free_func (g_object_unref);
  for (guint i = 0; i < count; ++i)
    g_ptr_array_add (versions, g_list_model_get_item (model, i));
  publish_versions (base, versions);
}

static void
progress (guint finished, guint total, gpointer data)
{
  g_signal_emit (data, progress_signal, 0, finished, total);
}

static void
probes_finished (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) source;
  g_autoptr (MeshJavaInstallList) list = data;
  g_autoptr (GPtrArray) waiting = g_steal_pointer (&list->waiting);
  g_autoptr (GError) error = NULL;
  g_autoptr (GPtrArray) results = mesh_java_probe_finish (result, &error);
  if (results)
    {
      g_autoptr (GPtrArray) versions = g_ptr_array_new_with_free_func (g_object_unref);
      for (guint i = 0; i < results->len; ++i)
        {
          const MeshJavaCheckResult *check = results->pdata[i];
          if (check->validity == MESH_JAVA_CHECK_VALID)
            g_ptr_array_add (versions, mesh_java_install_new (check->path, check->version.text,
                                                              check->architecture, check->vendor));
        }
      publish_versions (MESH_VERSION_LIST (list), versions);
    }
  for (guint i = 0; i < waiting->len; ++i)
    {
      GTask *task = waiting->pdata[i];
      if (g_task_return_error_if_cancelled (task))
        continue;
      if (error)
        g_task_return_error (task, g_error_copy (error));
      else
        g_task_return_boolean (task, TRUE);
    }
}

static void
discover_paths (GTask *task, gpointer source, gpointer data, GCancellable *cancellable)
{
  (void) source;
  (void) cancellable;
  g_task_return_pointer (task, mesh_java_find_paths (data), (GDestroyNotify) g_strfreev);
}

static void
paths_ready (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) data;
  MeshJavaInstallList *list = MESH_JAVA_INSTALL_LIST (source);
  g_auto (GStrv) paths = g_task_propagate_pointer (G_TASK (result), NULL);
  const MeshJavaCheckOptions options = { .checker_jar = list->jar, .launcher_binary_directory = list->directory };
  mesh_java_probe_async ((const gchar *const *) paths, &options, NULL, progress, list, probes_finished, g_object_ref (list));
}

static void
load_async (MeshVersionList *base, GCancellable *cancellable, GAsyncReadyCallback callback, gpointer data)
{
  MeshJavaInstallList *list = MESH_JAVA_INSTALL_LIST (base);
  g_autoptr (GTask) task = g_task_new (base, cancellable, callback, data);
  g_task_set_source_tag (task, load_async);
  if (g_task_return_error_if_cancelled (task))
    return;
  if (list->waiting)
    {
      g_ptr_array_add (list->waiting, g_steal_pointer (&task));
      return;
    }
  list->waiting = g_ptr_array_new_with_free_func (g_object_unref);
  g_ptr_array_add (list->waiting, g_steal_pointer (&task));
  g_autoptr (GTask) discovery = g_task_new (list, NULL, paths_ready, NULL);
  g_task_set_source_tag (discovery, load_async);
  g_task_set_task_data (discovery, mesh_java_managed_root (list->settings), g_free);
  g_task_run_in_thread (discovery, discover_paths);
}

static gboolean
load_finish (MeshVersionList *list, GAsyncResult *result, GError **error)
{
  g_return_val_if_fail (g_task_is_valid (result, list), FALSE);
  return g_task_propagate_boolean (G_TASK (result), error);
}

static void
mesh_java_install_list_class_init (MeshJavaInstallListClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = mesh_java_install_list_finalize;
  MeshVersionListClass *list = MESH_VERSION_LIST_CLASS (klass);
  list->load_async = load_async;
  list->load_finish = load_finish;
  list->sort = sort;
  progress_signal = g_signal_new ("progress", G_TYPE_FROM_CLASS (klass), G_SIGNAL_RUN_LAST,
                                  0, NULL, NULL, NULL, G_TYPE_NONE, 2, G_TYPE_UINT, G_TYPE_UINT);
}

static void
mesh_java_install_list_init (MeshJavaInstallList *list)
{
  (void) list;
}

MeshJavaInstallList *
mesh_java_install_list_new (MeshSettings *settings, const gchar *checker_jar, const gchar *launcher_binary_directory)
{
  MeshJavaInstallList *list = g_object_new (MESH_TYPE_JAVA_INSTALL_LIST, NULL);
  list->settings = settings ? g_object_ref (settings) : NULL;
  list->jar = g_strdup (checker_jar);
  list->directory = g_strdup (launcher_binary_directory);
  return list;
}

MeshVersionProxy *
mesh_java_install_list_proxy (MeshJavaInstallList *list)
{
  const guint64 fields = MESH_VERSION_FIELD_MASK (MESH_VERSION_NAME) | MESH_VERSION_FIELD_MASK (MESH_VERSION_ID) |
                         MESH_VERSION_FIELD_MASK (MESH_VERSION_ARCHITECTURE) | MESH_VERSION_FIELD_MASK (MESH_VERSION_PATH) |
                         MESH_VERSION_FIELD_MASK (MESH_VERSION_RECOMMENDED);
  MeshVersionProxy *proxy = mesh_version_proxy_new (fields, mesh_java_install_read_field, mesh_java_install_compare, NULL, NULL);
  mesh_version_proxy_set_source (proxy, mesh_version_list_model (MESH_VERSION_LIST (list)));
  return proxy;
}
