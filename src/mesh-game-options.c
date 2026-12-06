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

#include "mesh-game-options.h"

#include "mesh-file-system.h"

struct _MeshGameOption
{
  GObject parent_instance;
  gchar *key;
  gchar *value;
};

struct _MeshGameOptions
{
  GObject parent_instance;
  gchar *path;
  GListStore *store;
  gint version;
  gboolean loaded;
};

G_DEFINE_FINAL_TYPE (MeshGameOption, mesh_game_option, G_TYPE_OBJECT)
G_DEFINE_FINAL_TYPE (MeshGameOptions, mesh_game_options, G_TYPE_OBJECT)

static void
option_finalize (GObject *object)
{
  MeshGameOption *option = MESH_GAME_OPTION (object);
  g_free (option->key);
  g_free (option->value);
  G_OBJECT_CLASS (mesh_game_option_parent_class)->finalize (object);
}

static void
options_finalize (GObject *object)
{
  MeshGameOptions *options = MESH_GAME_OPTIONS (object);
  g_free (options->path);
  g_clear_object (&options->store);
  G_OBJECT_CLASS (mesh_game_options_parent_class)->finalize (object);
}

static void
mesh_game_option_class_init (MeshGameOptionClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = option_finalize;
}

static void
mesh_game_option_init (MeshGameOption *option)
{
  (void) option;
}

static void
mesh_game_options_class_init (MeshGameOptionsClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = options_finalize;
}

static void
mesh_game_options_init (MeshGameOptions *options)
{
  options->store = g_list_store_new (MESH_TYPE_GAME_OPTION);
}

const gchar *
mesh_game_option_key (MeshGameOption *option)
{
  return option->key;
}

const gchar *
mesh_game_option_value (MeshGameOption *option)
{
  return option->value;
}

MeshGameOptions *
mesh_game_options_new (const gchar *path)
{
  MeshGameOptions *options = g_object_new (MESH_TYPE_GAME_OPTIONS, NULL);
  options->path = mesh_fs_absolute (path);
  mesh_game_options_reload (options, NULL);
  return options;
}

GListModel *
mesh_game_options_model (MeshGameOptions *options)
{
  return G_LIST_MODEL (options->store);
}

gboolean
mesh_game_options_is_loaded (MeshGameOptions *options)
{
  return options->loaded;
}

gint
mesh_game_options_version (MeshGameOptions *options)
{
  return options->version;
}

gboolean
mesh_game_options_reload (MeshGameOptions *options, GError **error)
{
  g_autoptr (GFile) file = g_file_new_for_path (options->path);
  g_autoptr (GBytes) bytes = mesh_fs_read_limited (file, 16 * 1024 * 1024, NULL, error);
  options->loaded = bytes != NULL;
  options->version = 0;
  g_autoptr (GPtrArray) entries = g_ptr_array_new_with_free_func (g_object_unref);
  if (bytes && g_bytes_get_size (bytes))
    {
      gsize size;
      const gchar *raw = g_bytes_get_data (bytes, &size);
      g_autofree gchar *text = g_utf8_make_valid (raw, size);
      g_auto (GStrv) lines = g_strsplit (text, "\n", -1);
      for (guint i = 0; lines[i]; ++i)
        {
          gchar *line = lines[i];
          gchar *separator = strchr (line, ':');
          if (!separator)
            continue;
          if (g_str_has_suffix (line, "\r"))
            line[strlen (line) - 1] = '\0';
          *separator = '\0';
          if (g_str_equal (line, "version"))
            {
              gint64 version = 0;
              if (g_ascii_string_to_signed (separator + 1, 10, G_MININT, G_MAXINT, &version, NULL))
                options->version = version;
              continue;
            }
          MeshGameOption *option = g_object_new (MESH_TYPE_GAME_OPTION, NULL);
          option->key = g_strdup (line);
          option->value = g_strdup (separator + 1);
          g_ptr_array_add (entries, option);
        }
    }
  g_list_store_splice (options->store, 0, g_list_model_get_n_items (G_LIST_MODEL (options->store)), entries->pdata, entries->len);
  return options->loaded;
}

gboolean
mesh_game_options_save (MeshGameOptions *options, GError **error)
{
  g_autoptr (GString) text = g_string_new (NULL);
  if (options->version)
    g_string_append_printf (text, "version:%d\n", options->version);
  GListModel *model = G_LIST_MODEL (options->store);
  for (guint i = 0; i < g_list_model_get_n_items (model); ++i)
    {
      g_autoptr (MeshGameOption) option = g_list_model_get_item (model, i);
      g_string_append_printf (text, "%s:%s\n", option->key, option->value);
    }
  g_autoptr (GBytes) bytes = g_bytes_new (text->str, text->len);
  return mesh_fs_write (options->path, bytes, error);
}
