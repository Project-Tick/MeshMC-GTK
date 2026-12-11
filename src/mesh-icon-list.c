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

#include "mesh-icon-list.h"

#include <string.h>

#include "mesh-file-system.h"
#include "mesh-icon-engine.h"
#include "mesh-icon-utils.h"

#define ICON_RESOURCE_PATH "/org/gnome/gitlab/msduman/MeshMC/instance-icons"

typedef struct
{
  gchar *path;
  gchar *fingerprint;
  gint rank;
} IconFile;

struct _MeshIconList
{
  GObject parent;
  GListStore *model;
  GHashTable *entries;
  GHashTable *builtins;
  GFileMonitor *monitor;
  GtkIconTheme *theme;
  gchar *directory;
  gchar *default_key;
};

enum
{
  ICON_UPDATED,
  ICON_RENAMED,
  N_SIGNALS
};
static guint signals[N_SIGNALS];

G_DEFINE_TYPE (MeshIconList, mesh_icon_list, G_TYPE_OBJECT)

static void
mesh_icon_list_dispose (GObject *object)
{
  MeshIconList *list = MESH_ICON_LIST (object);
  mesh_icon_list_stop_watching (list);
  g_clear_object (&list->model);
  g_clear_object (&list->theme);
  g_clear_pointer (&list->entries, g_hash_table_unref);
  g_clear_pointer (&list->builtins, g_hash_table_unref);
  G_OBJECT_CLASS (mesh_icon_list_parent_class)->dispose (object);
}

static void
mesh_icon_list_finalize (GObject *object)
{
  MeshIconList *list = MESH_ICON_LIST (object);
  g_free (list->directory);
  g_free (list->default_key);
  G_OBJECT_CLASS (mesh_icon_list_parent_class)->finalize (object);
}

static void
mesh_icon_list_class_init (MeshIconListClass *klass)
{
  GObjectClass *object = G_OBJECT_CLASS (klass);
  object->dispose = mesh_icon_list_dispose;
  object->finalize = mesh_icon_list_finalize;
  signals[ICON_UPDATED] = g_signal_new ("icon-updated", G_TYPE_FROM_CLASS (klass), G_SIGNAL_RUN_LAST,
                                        0, NULL, NULL, NULL, G_TYPE_NONE, 1, G_TYPE_STRING);
  signals[ICON_RENAMED] = g_signal_new ("icon-renamed", G_TYPE_FROM_CLASS (klass), G_SIGNAL_RUN_LAST,
                                        0, NULL, NULL, NULL, G_TYPE_NONE, 2, G_TYPE_STRING, G_TYPE_STRING);
}

static void
free_optional_object (gpointer data)
{
  if (data)
    g_object_unref (data);
}

static void
mesh_icon_list_init (MeshIconList *list)
{
  list->model = g_list_store_new (MESH_TYPE_ICON);
  list->entries = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, g_object_unref);
  list->builtins = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, free_optional_object);
}

static void
icon_file_free (gpointer data)
{
  IconFile *file = data;
  g_free (file->path);
  g_free (file->fingerprint);
  g_free (file);
}

static GHashTable *
scan (const gchar *directory, GError **error)
{
  g_autoptr (GHashTable) files = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, icon_file_free);
  g_autoptr (GFile) dir = g_file_new_for_path (directory);
  g_autoptr (GFileEnumerator) scan = g_file_enumerate_children (dir,
                                                                "standard::name,standard::type,standard::is-hidden,time::modified,time::modified-usec,standard::size,etag::value",
                                                                G_FILE_QUERY_INFO_NOFOLLOW_SYMLINKS, NULL, error);
  if (!scan)
    return NULL;
  for (;;)
    {
      GFileInfo *info;
      GFile *child;
      if (!g_file_enumerator_iterate (scan, &info, &child, NULL, error))
        return NULL;
      if (!info)
        return g_steal_pointer (&files);
      const gchar *name = g_file_info_get_name (info);
      const gchar *dot = strchr (name, '.');
      if (!dot || dot == name || g_file_info_get_is_hidden (info) ||
          g_file_info_get_file_type (info) != G_FILE_TYPE_REGULAR)
        continue;
      const gint extension_rank = mesh_icon_extension_rank (name);
      const gint rank = extension_rank < 0 ? G_MAXINT : extension_rank;
      g_autofree gchar *key = g_strndup (name, dot - name);
      g_autofree gchar *path = g_file_get_path (child);
      IconFile *previous = g_hash_table_lookup (files, key);
      if (previous && (previous->rank < rank || (previous->rank == rank && g_strcmp0 (previous->path, path) <= 0)))
        continue;
      if (!gdk_pixbuf_get_file_info (path, NULL, NULL))
        continue;
      IconFile *file = g_new0 (IconFile, 1);
      file->rank = rank;
      file->path = g_steal_pointer (&path);
      const gchar *etag = g_file_info_get_etag (info);
      file->fingerprint = g_strdup_printf ("%s:%" G_GUINT64_FORMAT ".%u:%" G_GOFFSET_FORMAT,
                                           etag ? etag : "", g_file_info_get_attribute_uint64 (info, G_FILE_ATTRIBUTE_TIME_MODIFIED),
                                           g_file_info_get_attribute_uint32 (info, G_FILE_ATTRIBUTE_TIME_MODIFIED_USEC), g_file_info_get_size (info));
      g_hash_table_replace (files, g_steal_pointer (&key), file);
    }
}

static void
notify_updated (MeshIconList *list, const gchar *key)
{
  g_signal_emit (list, signals[ICON_UPDATED], 0, key);
  if (g_str_equal (key, "logo") || g_strcmp0 (key, list->default_key) == 0)
    g_signal_emit (list, signals[ICON_UPDATED], 0, "default");
}

static void
apply_scan (MeshIconList *list, GHashTable *files)
{
  g_autoptr (GHashTable) keys = g_hash_table_new (g_str_hash, g_str_equal);
  GHashTableIter it;
  gpointer key;
  g_hash_table_iter_init (&it, list->builtins);
  while (g_hash_table_iter_next (&it, &key, NULL))
    g_hash_table_add (keys, key);
  g_hash_table_iter_init (&it, files);
  while (g_hash_table_iter_next (&it, &key, NULL))
    g_hash_table_add (keys, key);

  g_autoptr (GHashTable) next = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, g_object_unref);
  g_autoptr (GPtrArray) rows = g_ptr_array_new ();
  g_autoptr (GPtrArray) changed = g_ptr_array_new_with_free_func (g_free);
  g_autoptr (GList) ordered = g_hash_table_get_keys (keys);
  ordered = g_list_sort (g_steal_pointer (&ordered), (GCompareFunc) g_strcmp0);
  for (GList *item = ordered; item; item = item->next)
    {
      const gchar *name = item->data;
      IconFile *file = g_hash_table_lookup (files, name);
      MeshIcon *old = g_hash_table_lookup (list->entries, name);
      if (old && g_strcmp0 (mesh_icon_path (old), file ? file->path : NULL) == 0 &&
          g_strcmp0 (mesh_icon_fingerprint (old), file ? file->fingerprint : NULL) == 0)
        {
          g_hash_table_insert (next, g_strdup (name), g_object_ref (old));
          g_ptr_array_add (rows, old);
          continue;
        }
      GdkPaintable *builtin = g_hash_table_lookup (list->builtins, name);
      const gchar *themed = g_hash_table_contains (list->builtins, name) && !g_str_equal (name, "logo") ? name : NULL;
      g_autoptr (GdkPaintable) custom = file ? mesh_icon_from_file (file->path) : NULL;
      if (!custom && !g_hash_table_contains (list->builtins, name))
        continue;
      MeshIcon *icon = mesh_icon_new (name, NULL, builtin, themed, custom, custom ? file->path : NULL,
                                      custom ? file->fingerprint : NULL);
      g_hash_table_insert (next, g_strdup (name), icon);
      g_ptr_array_add (rows, icon);
      g_ptr_array_add (changed, g_strdup (name));
    }
  g_hash_table_iter_init (&it, list->entries);
  while (g_hash_table_iter_next (&it, &key, NULL))
    if (!g_hash_table_contains (next, key))
      g_ptr_array_add (changed, g_strdup (key));
  if (changed->len)
    {
      g_hash_table_unref (list->entries);
      list->entries = g_steal_pointer (&next);
      g_list_store_splice (list->model, 0, g_list_model_get_n_items (G_LIST_MODEL (list->model)), rows->pdata, rows->len);
      for (guint i = 0; i < changed->len; ++i)
        notify_updated (list, changed->pdata[i]);
    }
}

gboolean
mesh_icon_list_reload (MeshIconList *list, GError **error)
{
  g_autoptr (GHashTable) files = scan (list->directory, error);
  if (!files)
    return FALSE;
  apply_scan (list, files);
  return TRUE;
}

static void
directory_changed (GFileMonitor *monitor, GFile *file, GFile *other, GFileMonitorEvent event, MeshIconList *list)
{
  (void) monitor;
  (void) file;
  (void) other;
  if (event != G_FILE_MONITOR_EVENT_CHANGED)
    mesh_icon_list_reload (list, NULL);
}

static GFileMonitor *
monitor_directory (const gchar *path, MeshIconList *list, GError **error)
{
  g_autoptr (GFile) dir = g_file_new_for_path (path);
  GFileMonitor *monitor = g_file_monitor_directory (dir, G_FILE_MONITOR_WATCH_MOVES, NULL, error);
  if (monitor)
    g_signal_connect_object (monitor, "changed", G_CALLBACK (directory_changed), list, G_CONNECT_DEFAULT);
  return monitor;
}

gboolean
mesh_icon_list_start_watching (MeshIconList *list, GError **error)
{
  if (!list->monitor)
    list->monitor = monitor_directory (list->directory, list, error);
  return list->monitor != NULL;
}

void
mesh_icon_list_stop_watching (MeshIconList *list)
{
  if (list->monitor)
    g_file_monitor_cancel (list->monitor);
  g_clear_object (&list->monitor);
}

gboolean
mesh_icon_list_set_directory (MeshIconList *list, const gchar *path, GError **error)
{
  g_autofree gchar *canonical = g_canonicalize_filename (path, NULL);
  if (!mesh_fs_ensure_directory (canonical, error))
    return FALSE;
  if (g_strcmp0 (canonical, list->directory) == 0)
    return mesh_icon_list_reload (list, error);
  g_autoptr (GHashTable) files = scan (canonical, error);
  if (!files)
    return FALSE;
  g_autoptr (GFileMonitor) next = monitor_directory (canonical, list, NULL);
  mesh_icon_list_stop_watching (list);
  g_free (list->directory);
  list->directory = g_steal_pointer (&canonical);
  list->monitor = g_steal_pointer (&next);
  apply_scan (list, files);
  return TRUE;
}

static void
apply_setting (MeshIconList *list, const gchar *id, GVariant *value)
{
  if (!value || !g_variant_is_of_type (value, G_VARIANT_TYPE_STRING))
    return;
  const gchar *text = g_variant_get_string (value, NULL);
  if (g_str_equal (id, "IconsDir") && *text)
    {
      g_autoptr (GError) error = NULL;
      if (!mesh_icon_list_set_directory (list, text, &error))
        g_warning ("Could not change icons directory: %s", error->message);
    }
  if (g_str_equal (id, "DefaultInstanceIcon"))
    mesh_icon_list_set_default (list, text);
}

static void
setting_changed (MeshSettings *settings, MeshSetting *setting, GVariant *value, MeshIconList *list)
{
  (void) settings;
  apply_setting (list, mesh_setting_id (setting), value);
}

static void
setting_reset (MeshSettings *settings, MeshSetting *setting, MeshIconList *list)
{
  g_autoptr (GVariant) value = mesh_settings_get (settings, mesh_setting_id (setting));
  apply_setting (list, mesh_setting_id (setting), value);
}

static void
load_resources (MeshIconList *list, gboolean all)
{
  mesh_icon_resources_ensure ();
  g_auto (GStrv) files = g_resources_enumerate_children (ICON_RESOURCE_PATH, G_RESOURCE_LOOKUP_FLAGS_NONE, NULL);
  for (gchar **file = files; file && *file; ++file)
    {
      const gchar *extension = strrchr (*file, '.');
      if (!extension || (!all && !g_str_equal (*file, "logo.svg")))
        continue;
      g_autofree gchar *key = g_strndup (*file, extension - *file);
      if (g_hash_table_contains (list->builtins, key))
        continue;
      g_autofree gchar *path = g_strconcat (ICON_RESOURCE_PATH "/", *file, NULL);
      g_hash_table_insert (list->builtins, g_steal_pointer (&key), mesh_file_icon_new_resource (path));
    }
}

MeshIconList *
mesh_icon_list_new (const gchar *const *builtin_paths, const gchar *directory, GdkPaintable *logo, GtkIconTheme *theme, MeshSettings *settings, GError **error)
{
  g_autoptr (MeshIconList) list = g_object_new (MESH_TYPE_ICON_LIST, NULL);
  list->theme = theme ? g_object_ref (theme) : NULL;
  for (; builtin_paths && *builtin_paths; ++builtin_paths)
    {
      g_autoptr (GHashTable) files = scan (*builtin_paths, NULL);
      if (!files)
        continue;
      GHashTableIter it;
      gpointer key, data;
      g_hash_table_iter_init (&it, files);
      while (g_hash_table_iter_next (&it, &key, &data))
        {
          IconFile *file = data;
          if (!g_hash_table_contains (list->builtins, key))
            g_hash_table_insert (list->builtins, g_strdup (key), mesh_icon_from_file (file->path));
        }
    }
  if (logo)
    g_hash_table_replace (list->builtins, g_strdup ("logo"), g_object_ref (logo));
  if (!builtin_paths || !g_hash_table_contains (list->builtins, "logo"))
    load_resources (list, !builtin_paths);
  g_autoptr (GVariant) configured = settings ? mesh_settings_get (settings, "IconsDir") : NULL;
  if (configured && g_variant_is_of_type (configured, G_VARIANT_TYPE_STRING) && *g_variant_get_string (configured, NULL))
    directory = g_variant_get_string (configured, NULL);
  if (!mesh_icon_list_set_directory (list, directory, error))
    return NULL;
  if (settings)
    {
      g_autoptr (GVariant) value = mesh_settings_get (settings, "DefaultInstanceIcon");
      apply_setting (list, "DefaultInstanceIcon", value);
      g_signal_connect_object (settings, "setting-changed", G_CALLBACK (setting_changed), list, G_CONNECT_DEFAULT);
      g_signal_connect_object (settings, "setting-reset", G_CALLBACK (setting_reset), list, G_CONNECT_DEFAULT);
    }
  return g_steal_pointer (&list);
}

GListModel *
mesh_icon_list_model (MeshIconList *list)
{
  return G_LIST_MODEL (list->model);
}
const gchar *
mesh_icon_list_directory (MeshIconList *list)
{
  return list->directory;
}

const gchar *
mesh_icon_list_default_key (MeshIconList *list)
{
  return list->default_key && g_hash_table_contains (list->entries, list->default_key) ? list->default_key : "logo";
}

void
mesh_icon_list_set_default (MeshIconList *list, const gchar *key)
{
  if (!key || !*key || g_str_equal (key, "logo") || g_str_equal (key, "default"))
    key = NULL;
  if (g_strcmp0 (key, list->default_key) == 0)
    return;
  gchar *new_key = g_strdup (key);
  g_free (list->default_key);
  list->default_key = new_key;
  g_signal_emit (list, signals[ICON_UPDATED], 0, "default");
}

void
mesh_icon_list_add_theme (MeshIconList *list, const gchar *key)
{
  if (!g_hash_table_contains (list->builtins, key))
    {
      g_autoptr (GHashTable) files = scan (list->directory, NULL);
      if (!files)
        return;
      g_hash_table_insert (list->builtins, g_strdup (key), NULL);
      g_hash_table_remove (list->entries, key);
      apply_scan (list, files);
    }
}

MeshIcon *
mesh_icon_list_find (MeshIconList *list, const gchar *key)
{
  if (!key)
    return NULL;
  MeshIcon *icon = g_hash_table_lookup (list->entries, g_str_equal (key, "default") ? mesh_icon_list_default_key (list) : key);
  return icon ? g_object_ref (icon) : NULL;
}

GdkPaintable *
mesh_icon_list_lookup (MeshIconList *list, const gchar *key, gint size, gint scale)
{
  g_autoptr (MeshIcon) icon = mesh_icon_list_find (list, key);
  GdkPaintable *paintable = icon ? mesh_icon_paintable (icon, list->theme, size, scale) : NULL;
  if (paintable)
    return paintable;
  g_autoptr (MeshIcon) logo = mesh_icon_list_find (list, "logo");
  return logo ? mesh_icon_paintable (logo, list->theme, size, scale) : NULL;
}

GdkPaintable *
mesh_icon_list_lookup_local (MeshIconList *list, const gchar *key, const gchar *directory, gint size, gint scale)
{
  if (directory && key && *key && !g_str_equal (key, "default"))
    {
      g_autofree gchar *path = mesh_icon_find_best (directory, key);
      GdkPaintable *embedded = path ? mesh_icon_from_file (path) : NULL;
      if (embedded)
        return embedded;
    }
  return mesh_icon_list_lookup (list, key, size, scale);
}

gboolean
mesh_icon_list_has_file (MeshIconList *list, const gchar *key)
{
  g_autoptr (MeshIcon) icon = mesh_icon_list_find (list, key);
  return icon && !mesh_icon_is_builtin (icon);
}

static gboolean
valid_key (const gchar *key, GError **error)
{
  if (key && *key && g_utf8_validate (key, -1, NULL) && !strpbrk (key, ".:/\\<>\"|?*"))
    {
      for (const gchar *p = key; *p; ++p)
        if ((guchar) *p < 0x20)
          goto invalid;
      return TRUE;
    }
invalid:
  g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_FILENAME, "Invalid icon name");
  return FALSE;
}

gboolean
mesh_icon_list_rename (MeshIconList *list, const gchar *key, const gchar *new_key, GError **error)
{
  g_autoptr (MeshIcon) icon = mesh_icon_list_find (list, key);
  if (!icon || mesh_icon_is_builtin (icon) || g_str_equal (key, "default"))
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_NOT_SUPPORTED, "Only icons from the icons folder can be renamed");
      return FALSE;
    }
  if (g_strcmp0 (key, new_key) == 0)
    return TRUE;
  if (!valid_key (new_key, error))
    return FALSE;
  if (g_str_equal (new_key, "default") || g_hash_table_contains (list->entries, new_key))
    {
      g_set_error (error, G_IO_ERROR, G_IO_ERROR_EXISTS, "An icon named %s already exists", new_key);
      return FALSE;
    }
  const gchar *source = mesh_icon_path (icon);
  g_autofree gchar *base = g_path_get_basename (source);
  const gchar *dot = strrchr (base, '.');
  g_autofree gchar *name = g_strconcat (new_key, dot ? dot : "", NULL);
  g_autoptr (GFile) from = g_file_new_for_path (source);
  g_autoptr (GFile) to = g_file_new_build_filename (list->directory, name, NULL);
  if (!g_file_move (from, to, G_FILE_COPY_NOFOLLOW_SYMLINKS | G_FILE_COPY_NO_FALLBACK_FOR_MOVE, NULL, NULL, NULL, error))
    return FALSE;
  if (g_strcmp0 (key, list->default_key) == 0)
    mesh_icon_list_set_default (list, new_key);
  if (!mesh_icon_list_reload (list, error))
    return FALSE;
  g_signal_emit (list, signals[ICON_RENAMED], 0, key, new_key);
  return TRUE;
}

gboolean
mesh_icon_list_delete (MeshIconList *list, const gchar *key, GError **error)
{
  g_autoptr (MeshIcon) icon = mesh_icon_list_find (list, key);
  if (!icon || mesh_icon_is_builtin (icon) || g_str_equal (key, "default"))
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_NOT_SUPPORTED, "Only icons from the icons folder can be deleted");
      return FALSE;
    }
  g_autoptr (GFile) file = g_file_new_for_path (mesh_icon_path (icon));
  return g_file_delete (file, NULL, error) && mesh_icon_list_reload (list, error);
}

gboolean
mesh_icon_list_install (MeshIconList *list, const gchar *source, const gchar *key, GError **error)
{
  g_autofree gchar *name = g_path_get_basename (source);
  GdkPixbufFormat *format = gdk_pixbuf_get_file_info (source, NULL, NULL);
  if (!format || (!key && mesh_icon_extension_rank (name) < 0))
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "Unsupported icon image");
      return FALSE;
    }
  if (key)
    {
      if (!valid_key (key, error))
        return FALSE;
      if (mesh_icon_list_has_file (list, key) || g_str_equal (key, "default"))
        {
          g_set_error (error, G_IO_ERROR, G_IO_ERROR_EXISTS, "An icon file named %s already exists", key);
          return FALSE;
        }
      g_auto (GStrv) extensions = gdk_pixbuf_format_get_extensions (format);
      g_autofree gchar *format_name = gdk_pixbuf_format_get_name (format);
      const gchar *ext = g_str_equal (format_name, "jpeg") ? "jpg" : extensions && extensions[0] ? extensions[0]
                                                                                                 : format_name;
      g_free (name);
      name = g_strconcat (key, ".", ext, NULL);
    }
  g_autoptr (GFile) from = g_file_new_for_path (source);
  g_autoptr (GFile) to = g_file_new_build_filename (list->directory, name, NULL);
  return g_file_copy (from, to, G_FILE_COPY_NONE, NULL, NULL, NULL, error) && mesh_icon_list_reload (list, error);
}

gboolean
mesh_icon_list_save (MeshIconList *list, const gchar *key, const gchar *path, const gchar *format, GError **error)
{
  g_autoptr (GdkPaintable) icon = mesh_icon_list_lookup (list, key, 128, 1);
  return mesh_icon_save_square (icon, path, format, error);
}

gchar *
mesh_icon_list_install_unique (MeshIconList *list, const gchar *source, const gchar *key, GError **error)
{
  if (!valid_key (key, error))
    return NULL;
  g_autoptr (GFile) incoming = g_file_new_for_path (source);
  g_autoptr (GBytes) pixels = mesh_fs_read_limited (incoming, 8 * 1024 * 1024, NULL, NULL);
  for (guint index = 1; index > 0; ++index)
    {
      g_autofree gchar *candidate = index == 1 ? g_strdup (key) : g_strdup_printf ("%s_%u", key, index);
      g_autoptr (MeshIcon) existing = mesh_icon_list_find (list, candidate);
      const gchar *path = existing ? mesh_icon_path (existing) : NULL;
      if (path)
        {
          g_autoptr (GFile) stored = g_file_new_for_path (path);
          g_autoptr (GBytes) previous = pixels ? mesh_fs_read_limited (stored, 8 * 1024 * 1024, NULL, NULL) : NULL;
          if (previous && g_bytes_equal (pixels, previous))
            return g_steal_pointer (&candidate);
          continue;
        }
      if (existing)
        continue;
      g_autoptr (GError) problem = NULL;
      if (mesh_icon_list_install (list, source, candidate, &problem))
        return g_steal_pointer (&candidate);
      if (!g_error_matches (problem, G_IO_ERROR, G_IO_ERROR_EXISTS))
        {
          g_propagate_error (error, g_steal_pointer (&problem));
          return NULL;
        }
    }
  g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_NO_SPACE, "No unused icon name is available");
  return NULL;
}
