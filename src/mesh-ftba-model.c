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

#include "mesh-file-system.h"
#include "mesh-ftb-app-pages.h"
#include "mesh-gradle-specifier.h"
#include "mesh-json-format.h"
#include "mesh-strings.h"

static void
pack_free (gpointer data)
{
  MeshFtbAppPack *pack = data;
  g_free (pack->id);
  g_free (pack->name);
  g_free (pack->directory);
  g_free (pack->description);
  g_free (pack->authors);
  g_free (pack->minecraft);
  g_free (pack->loader_uid);
  g_free (pack->loader_version);
  g_free (pack->icon_file);
  g_clear_pointer (&pack->icon_bytes, g_bytes_unref);
  g_free (pack);
}

static gchar *
app_path (void)
{
#ifdef __APPLE__
  return g_build_filename (g_get_home_dir (), "Library", "Application Support", ".ftba", NULL);
#elif defined G_OS_WIN32
  const gchar *local = g_getenv ("LOCALAPPDATA");
  return local ? g_build_filename (local, ".ftba", NULL) : NULL;
#else
  return g_build_filename (g_get_home_dir (), ".ftba", NULL);
#endif
}

static JsonObject *
read_json (const gchar *path)
{
  g_autoptr (GFile) file = g_file_new_for_path (path);
  g_autoptr (GBytes) raw = mesh_fs_read_limited (file, 4 * 1024 * 1024, NULL, NULL);
  g_autoptr (JsonNode) node = raw ? mesh_json_parse (raw, TRUE, NULL) : NULL;
  JsonObject *object = node ? mesh_json_require_object (node, "FTB App data", NULL) : NULL;
  return object ? json_object_ref (object) : NULL;
}

static gchar *
instance_root (const gchar *app)
{
  g_autofree gchar *settings = g_build_filename (app, "storage", "settings.json", NULL);
  if (!g_file_test (settings, G_FILE_TEST_IS_REGULAR))
    {
      g_free (settings);
      settings = g_build_filename (app, "bin", "settings.json", NULL);
    }
  g_autoptr (JsonObject) root = read_json (settings);
  const gchar *path = root ? json_object_get_string_member_with_default (root, "instanceLocation", "") : "";
  return *path ? g_canonicalize_filename (path, app) : NULL;
}

static gboolean
loader_library (MeshFtbAppPack *pack, JsonArray *libraries, gboolean *neo)
{
  for (guint i = 0; libraries && i < json_array_get_length (libraries); ++i)
    {
      JsonObject *record = mesh_json_require_object (json_array_get_element (libraries, i), "library", NULL);
      const gchar *maven = record ? json_object_get_string_member_with_default (record, "name", "") : "";
      g_autoptr (MeshGradleSpecifier) artifact = mesh_gradle_specifier_new (maven);
      if (!mesh_gradle_specifier_valid (artifact))
        continue;
      g_autofree gchar *prefix = mesh_gradle_specifier_prefix (artifact);
      if (g_str_has_prefix (prefix, "net.neoforged.fancymodloader:"))
        {
          *neo = TRUE;
          return FALSE;
        }
      const gchar *uid = NULL;
      if (g_str_equal (prefix, "net.minecraftforge:forge") || g_str_equal (prefix, "net.minecraftforge:minecraftforge"))
        uid = "net.minecraftforge";
      else if (g_str_equal (prefix, "net.fabricmc:fabric-loader"))
        uid = "net.fabricmc.fabric-loader";
      else if (g_str_equal (prefix, "org.quiltmc:quilt-loader"))
        uid = "org.quiltmc.quilt-loader";
      if (uid)
        {
          const gchar *version = mesh_gradle_specifier_version (artifact);
          g_autofree gchar *prefix_version = g_strconcat (pack->minecraft, "-", NULL);
          g_autofree gchar *suffix_version = g_strconcat ("-", pack->minecraft, NULL);
          g_autofree gchar *normal = g_strdup (g_str_has_prefix (version, prefix_version) ? version + strlen (prefix_version) : version);
          if (g_str_has_suffix (normal, suffix_version))
            normal[strlen (normal) - strlen (suffix_version)] = '\0';
          pack->loader_uid = g_strdup (uid);
          pack->loader_version = g_steal_pointer (&normal);
          return TRUE;
        }
    }
  return FALSE;
}

static void
resolve_loader (MeshFtbAppPack *pack, const gchar *app, const gchar *id)
{
  if (!mesh_meta_valid_segment (id))
    return;
  g_autofree gchar *name = g_strconcat (id, ".json", NULL);
  g_autofree gchar *path = g_build_filename (app, "bin", "versions", id, name, NULL);
  g_autoptr (JsonObject) root = read_json (path);
  if (!root)
    return;
  JsonArray *libraries = mesh_json_require_array (json_object_get_member (root, "libraries"), "libraries", NULL);
  gboolean neo = FALSE;
  if (loader_library (pack, libraries, &neo))
    return;
  JsonObject *args = mesh_json_require_object (json_object_get_member (root, "arguments"), "arguments", NULL);
  JsonArray *game = args ? mesh_json_require_array (json_object_get_member (args, "game"), "game arguments", NULL) : NULL;
  gboolean next = FALSE;
  for (guint i = 0; game && i < json_array_get_length (game); ++i)
    {
      const gchar *argument = mesh_json_require_string (json_array_get_element (game, i), "argument", NULL);
      if (!argument)
        continue;
      if (next)
        {
          pack->loader_uid = g_strdup (neo ? "net.neoforged" : "net.minecraftforge");
          pack->loader_version = g_strdup (argument);
          return;
        }
      if (g_str_equal (argument, "--fml.neoForgeVersion"))
        {
          neo = TRUE;
          next = TRUE;
        }
      else if (g_str_equal (argument, "--fml.forgeVersion"))
        next = TRUE;
    }
}

static void
load_icon (MeshFtbAppPack *pack, const gchar *directory)
{
  g_autofree gchar *icon = g_build_filename (directory, "folder.jpg", NULL);
  if (g_file_test (icon, G_FILE_TEST_IS_REGULAR))
    {
      pack->icon_file = g_steal_pointer (&icon);
      return;
    }
  g_autofree gchar *path = g_build_filename (directory, ".ftbapp", "logo", NULL);
  g_autoptr (GFile) file = g_file_new_for_path (path);
  g_autoptr (GBytes) content = mesh_fs_read_limited (file, 8 * 1024 * 1024, NULL, NULL);
  if (content && g_bytes_get_size (content) > 1)
    pack->icon_bytes = g_bytes_new_from_bytes (content, 1, g_bytes_get_size (content) - 1);
}

static MeshContentProject *
record (const gchar *app, const gchar *directory)
{
  if (!g_file_test (directory, G_FILE_TEST_IS_DIR) || g_file_test (directory, G_FILE_TEST_IS_SYMLINK))
    return NULL;
  g_autofree gchar *path = g_build_filename (directory, "instance.json", NULL);
  g_autoptr (JsonObject) object = read_json (path);
  if (!object || !json_object_get_boolean_member_with_default (object, "installComplete", TRUE))
    return NULL;
  const gchar *name = json_object_get_string_member_with_default (object, "name", "");
  const gchar *game = json_object_get_string_member_with_default (object, "mcVersion", "");
  if (!*name || !mesh_meta_valid_segment (game))
    return NULL;
  MeshFtbAppPack *pack = g_new0 (MeshFtbAppPack, 1);
  gint64 id = json_object_get_int_member_with_default (object, "id", 0);
  pack->id = id ? g_strdup_printf ("%" G_GINT64_FORMAT, id) : g_path_get_basename (directory);
  pack->name = g_strdup (name);
  pack->directory = g_strdup (directory);
  pack->description = g_strdup (json_object_get_string_member_with_default (object, "description",
                                                                            C_ ("FTBApp", "Description is missing in the FTB App instance.")));
  pack->minecraft = g_strdup (game);
  JsonArray *authors = mesh_json_require_array (json_object_get_member (object, "authors"), "authors", NULL);
  g_autoptr (GString) list = g_string_new (NULL);
  for (guint i = 0; authors && i < json_array_get_length (authors); ++i)
    {
      const gchar *author = mesh_json_require_string (json_array_get_element (authors, i), "author", NULL);
      if (author && *author)
        {
          if (list->len)
            g_string_append (list, ", ");
          g_string_append (list, author);
        }
    }
  pack->authors = g_string_free (g_steal_pointer (&list), FALSE);
  resolve_loader (pack, app, json_object_get_string_member_with_default (object, "modLoader", ""));
  load_icon (pack, directory);
  const MeshContentProjectInfo info = { .id = pack->id, .name = pack->name, .authors = pack->authors, .description = pack->description };
  MeshContentProject *row = mesh_content_project_new (&info);
  g_object_set_data_full (G_OBJECT (row), "mesh-ftba-pack", pack, pack_free);
  return row;
}

static gint
compare (gconstpointer first, gconstpointer second)
{
  MeshContentProject *a = *(MeshContentProject *const *) first, *b = *(MeshContentProject *const *) second;
  return mesh_strings_natural_compare (mesh_content_project_info (a)->name, mesh_content_project_info (b)->name, FALSE);
}

GPtrArray *
mesh_ftba_model_scan (const gchar *app_directory)
{
  GPtrArray *rows = g_ptr_array_new_with_free_func (g_object_unref);
  g_autofree gchar *app = app_directory ? g_strdup (app_directory) : app_path ();
  g_autofree gchar *root = app ? instance_root (app) : NULL;
  g_autoptr (GDir) directory = root ? g_dir_open (root, 0, NULL) : NULL;
  if (!directory)
    return rows;
  const gchar *name;
  while ((name = g_dir_read_name (directory)))
    {
      g_autofree gchar *path = g_build_filename (root, name, NULL);
      MeshContentProject *row = record (app, path);
      if (row)
        g_ptr_array_add (rows, row);
    }
  g_ptr_array_sort (rows, compare);
  return rows;
}
