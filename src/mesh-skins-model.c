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

#include "mesh-skins-model.h"

#include <errno.h>
#include <string.h>

#include <glib/gstdio.h>

#include "mesh-file-system.h"
#include "mesh-skin-utils.h"

struct _MeshSkinsModel
{
  GObject parent;
  GPtrArray *builtins;
  GListStore *items;
  GFileMonitor *monitor;
  gchar *directory;
};

G_DEFINE_TYPE (MeshSkinsModel, mesh_skins_model, G_TYPE_OBJECT)
static void
finalize (GObject *object)
{
  MeshSkinsModel *model = MESH_SKINS_MODEL (object);
  mesh_skins_model_stop_watching (model);
  g_object_unref (model->items);
  g_ptr_array_unref (model->builtins);
  g_free (model->directory);
  G_OBJECT_CLASS (mesh_skins_model_parent_class)->finalize (object);
}
static void
mesh_skins_model_class_init (MeshSkinsModelClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = finalize;
}
static void
mesh_skins_model_init (MeshSkinsModel *model)
{
  model->items = g_list_store_new (MESH_TYPE_SKIN_ENTRY);
  model->builtins = g_ptr_array_new_with_free_func (g_object_unref);
}

GListModel *
mesh_skins_model_items (MeshSkinsModel *model)
{
  return G_LIST_MODEL (model->items);
}
const gchar *
mesh_skins_model_directory (MeshSkinsModel *model)
{
  return model->directory;
}

MeshSkinEntry *
mesh_skins_model_find (MeshSkinsModel *model, const gchar *name)
{
  const guint length = g_list_model_get_n_items (G_LIST_MODEL (model->items));
  for (guint i = 0; i < length; ++i)
    {
      g_autoptr (MeshSkinEntry) entry = g_list_model_get_item (G_LIST_MODEL (model->items), i);
      if (g_strcmp0 (name, mesh_skin_entry_name (entry)) == 0)
        return g_steal_pointer (&entry);
    }
  return NULL;
}
MeshSkinEntry *
mesh_skins_model_find_texture (MeshSkinsModel *model, const gchar *id)
{
  if (!id || !*id)
    return NULL;
  const guint length = g_list_model_get_n_items (G_LIST_MODEL (model->items));
  for (guint i = 0; i < length; ++i)
    {
      g_autoptr (MeshSkinEntry) entry = g_list_model_get_item (G_LIST_MODEL (model->items), i);
      if (g_str_equal (id, mesh_skin_entry_id (entry, MESH_SKIN_CLASSIC)) ||
          g_str_equal (id, mesh_skin_entry_id (entry, MESH_SKIN_SLIM)))
        return g_steal_pointer (&entry);
    }
  return NULL;
}

static gchar *
png_key (const gchar *filename)
{
  const gchar *dot = strrchr (filename, '.');
  if (!dot || dot == filename || g_ascii_strcasecmp (dot, ".png") || !g_utf8_validate (filename, -1, NULL))
    return NULL;
  return g_strndup (filename, dot - filename);
}

gboolean
mesh_skins_model_reload (MeshSkinsModel *model, GError **error)
{
  g_autoptr (GDir) dir = g_dir_open (model->directory, 0, error);
  if (!dir)
    return FALSE;
  g_autoptr (GPtrArray) rows = g_ptr_array_new_with_free_func (g_object_unref);
  g_autoptr (GHashTable) seen = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, NULL);
  for (guint i = 0; i < model->builtins->len; ++i)
    {
      MeshSkinEntry *skin = model->builtins->pdata[i];
      g_ptr_array_add (rows, g_object_ref (skin));
      g_hash_table_add (seen, g_strdup (mesh_skin_entry_name (skin)));
    }
  GList *names = NULL;
  const gchar *filename;
  while ((filename = g_dir_read_name (dir)))
    if (*filename != '.')
      names = g_list_prepend (names, g_strdup (filename));
  names = g_list_sort (names, (GCompareFunc) g_strcmp0);
  for (GList *item = names; item; item = item->next)
    {
      g_autofree gchar *key = png_key (item->data);
      if (!key || g_hash_table_contains (seen, key))
        continue;
      g_autofree gchar *path = g_build_filename (model->directory, item->data, NULL);
      g_autoptr (GFile) file = g_file_new_for_path (path);
      g_autoptr (GBytes) bytes = mesh_fs_read_limited (file, MESH_SKIN_MAX_BYTES, NULL, NULL);
      if (!bytes)
        continue;
      g_autoptr (MeshSkinEntry) previous = mesh_skins_model_find (model, key);
      if (!(previous && !g_strcmp0 (path, mesh_skin_entry_path (previous)) &&
            g_bytes_equal (bytes, mesh_skin_entry_data (previous, MESH_SKIN_CLASSIC))))
        g_clear_object (&previous);
      MeshSkinEntry *skin = previous ? g_steal_pointer (&previous) : mesh_skin_entry_from_bytes (key, path, bytes, NULL);
      if (skin)
        {
          g_ptr_array_add (rows, skin);
          g_hash_table_add (seen, g_steal_pointer (&key));
        }
    }
  g_list_free_full (names, g_free);
  const guint old_count = g_list_model_get_n_items (G_LIST_MODEL (model->items));
  guint lead = 0, tail = 0;
  while (lead < MIN (old_count, rows->len))
    {
      g_autoptr (MeshSkinEntry) old = g_list_model_get_item (G_LIST_MODEL (model->items), lead);
      if (old != rows->pdata[lead])
        break;
      ++lead;
    }
  while (tail < MIN (old_count, rows->len) - lead)
    {
      g_autoptr (MeshSkinEntry) old = g_list_model_get_item (G_LIST_MODEL (model->items), old_count - 1 - tail);
      if (old != rows->pdata[rows->len - 1 - tail])
        break;
      ++tail;
    }
  if (old_count != lead + tail || rows->len != lead + tail)
    g_list_store_splice (model->items, lead, old_count - lead - tail, rows->pdata + lead, rows->len - lead - tail);
  return TRUE;
}

static void
changed (GFileMonitor *monitor, GFile *file, GFile *other, GFileMonitorEvent event, MeshSkinsModel *model)
{
  (void) monitor;
  (void) file;
  (void) other;
  if (event != G_FILE_MONITOR_EVENT_CHANGED)
    mesh_skins_model_reload (model, NULL);
}
gboolean
mesh_skins_model_watch (MeshSkinsModel *model, GError **error)
{
  if (!model->monitor)
    {
      g_autoptr (GFile) dir = g_file_new_for_path (model->directory);
      model->monitor = g_file_monitor_directory (dir, G_FILE_MONITOR_WATCH_MOVES, NULL, error);
      if (!model->monitor)
        return FALSE;
      g_signal_connect_object (model->monitor, "changed", G_CALLBACK (changed), model, G_CONNECT_DEFAULT);
    }
  return TRUE;
}
void
mesh_skins_model_stop_watching (MeshSkinsModel *model)
{
  if (model->monitor)
    g_file_monitor_cancel (model->monitor);
  g_clear_object (&model->monitor);
}

gboolean
mesh_skins_model_set_directory (MeshSkinsModel *model, const gchar *directory, GError **error)
{
  g_autofree gchar *path = g_canonicalize_filename (directory, NULL);
  if (!mesh_fs_ensure_directory (path, error))
    return FALSE;
  if (g_strcmp0 (path, model->directory) == 0)
    return mesh_skins_model_reload (model, error);
  gchar *prior = model->directory;
  model->directory = g_steal_pointer (&path);
  if (!mesh_skins_model_reload (model, error))
    {
      g_free (model->directory);
      model->directory = prior;
      return FALSE;
    }
  g_free (prior);
  mesh_skins_model_stop_watching (model);
  mesh_skins_model_watch (model, NULL);
  return TRUE;
}
static void
setting_changed (MeshSettings *settings, MeshSetting *setting, GVariant *value, MeshSkinsModel *model)
{
  (void) settings;
  if (g_str_equal (mesh_setting_id (setting), "SkinsDir") && value && g_variant_is_of_type (value, G_VARIANT_TYPE_STRING))
    {
      const gchar *path = g_variant_get_string (value, NULL);
      if (*path)
        mesh_skins_model_set_directory (model, path, NULL);
    }
}
static void
setting_reset (MeshSettings *settings, MeshSetting *setting, MeshSkinsModel *model)
{
  g_autoptr (GVariant) value = mesh_settings_get (settings, mesh_setting_id (setting));
  setting_changed (settings, setting, value, model);
}

MeshSkinsModel *
mesh_skins_model_new (const gchar *directory, MeshSettings *settings, GError **error)
{
  g_autoptr (MeshSkinsModel) model = g_object_new (MESH_TYPE_SKINS_MODEL, NULL);
  static const gchar *const names[] = { "Steve", "Alex", "Ari", "Efe", "Kai", "Makena", "Noor", "Sunny", "Zuri" };
  for (guint i = 0; i < G_N_ELEMENTS (names); ++i)
    {
      MeshSkinEntry *entry = mesh_skin_entry_builtin (names[i], error);
      if (!entry)
        return NULL;
      g_ptr_array_add (model->builtins, entry);
    }
  g_autoptr (GVariant) value = settings ? mesh_settings_get (settings, "SkinsDir") : NULL;
  if (value && g_variant_is_of_type (value, G_VARIANT_TYPE_STRING) && *g_variant_get_string (value, NULL))
    directory = g_variant_get_string (value, NULL);
  if (!mesh_skins_model_set_directory (model, directory ? directory : "skins", error))
    return NULL;
  if (settings)
    {
      g_signal_connect_object (settings, "setting-changed", G_CALLBACK (setting_changed), model, G_CONNECT_DEFAULT);
      g_signal_connect_object (settings, "setting-reset", G_CALLBACK (setting_reset), model, G_CONNECT_DEFAULT);
    }
  return g_steal_pointer (&model);
}

static MeshSkinEntry *
publish_skin (MeshSkinsModel *model, GFile *staged, const gchar *name, GError **error)
{
  for (guint i = 0; i < 100; ++i)
    {
      g_autofree gchar *key = i ? g_strdup_printf ("%s_%u", name, i) : g_strdup (name);
      g_autoptr (MeshSkinEntry) existing = mesh_skins_model_find (model, key);
      if (existing)
        continue;
      g_autofree gchar *filename = g_strconcat (key, ".png", NULL);
      g_autofree gchar *path = g_build_filename (model->directory, filename, NULL);
      g_autoptr (GFile) file = g_file_new_for_path (path);
      g_autoptr (GError) move_error = NULL;
      if (!g_file_move (staged, file, G_FILE_COPY_NOFOLLOW_SYMLINKS | G_FILE_COPY_NO_FALLBACK_FOR_MOVE,
                        NULL, NULL, NULL, &move_error))
        {
          if (g_error_matches (move_error, G_IO_ERROR, G_IO_ERROR_EXISTS))
            continue;
          g_propagate_error (error, g_steal_pointer (&move_error));
          return NULL;
        }
      if (!mesh_skins_model_reload (model, error))
        return NULL;
      return mesh_skins_model_find (model, key);
    }
  g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_EXISTS, "No unused name for this skin");
  return NULL;
}

MeshSkinEntry *
mesh_skins_model_install (MeshSkinsModel *model, GBytes *bytes, const gchar *name, GError **error)
{
  if (!name || !*name || *name == '.' || !g_utf8_validate (name, -1, NULL) || strpbrk (name, "/\\:*?\"<>|"))
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_FILENAME, "Invalid skin name");
      return NULL;
    }
  g_autoptr (GdkPixbuf) decoded = mesh_skin_decode (bytes, error);
  if (!decoded)
    return NULL;
  g_autofree gchar *staging = g_build_filename (model->directory, ".import-XXXXXX", NULL);
  const gint fd = g_mkstemp (staging);
  if (fd == -1)
    {
      const gint cause = errno;
      g_set_error (error, G_IO_ERROR, g_io_error_from_errno (cause), "Could not stage skin: %s", g_strerror (cause));
      return NULL;
    }
  g_autoptr (GFile) file = g_file_new_for_path (staging);
  MeshSkinEntry *entry = NULL;
  if (g_close (fd, error) && mesh_fs_write (staging, bytes, error))
    entry = publish_skin (model, file, name, error);
  g_file_delete (file, NULL, NULL);
  return entry;
}

MeshSkinEntry *
mesh_skins_model_install_file (MeshSkinsModel *model, const gchar *file, GError **error)
{
  g_autofree gchar *basename = g_path_get_basename (file);
  g_autofree gchar *name = png_key (basename);
  if (!name)
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_FILENAME, "Expected a PNG skin");
      return NULL;
    }
  g_autoptr (GFile) path = g_file_new_for_path (file);
  g_autoptr (GBytes) bytes = mesh_fs_read_limited (path, MESH_SKIN_MAX_BYTES, NULL, error);
  return bytes ? mesh_skins_model_install (model, bytes, name, error) : NULL;
}

gboolean
mesh_skins_model_delete (MeshSkinsModel *model, const gchar *name, GError **error)
{
  g_autoptr (MeshSkinEntry) entry = mesh_skins_model_find (model, name);
  if (!entry || mesh_skin_entry_is_builtin (entry))
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_NOT_SUPPORTED, "Only custom skins can be deleted");
      return FALSE;
    }
  g_autoptr (GFile) file = g_file_new_for_path (mesh_skin_entry_path (entry));
  return g_file_delete (file, NULL, error) && mesh_skins_model_reload (model, error);
}
