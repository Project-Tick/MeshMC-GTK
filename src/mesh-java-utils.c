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

#include "mesh-java-utils.h"

#include <string.h>

#include "mesh-file-system.h"
#ifdef G_OS_WIN32
#include <windows.h>
#endif

#if defined(__linux__) || defined(__FreeBSD__)
static gchar *
clean_library_path (const gchar *value, const gchar *binary_directory)
{
  if (!binary_directory)
    return g_strdup (value);
  g_auto (GStrv) entries = g_strsplit (value, ":", -1);
  g_autoptr (GFile) bin = g_file_new_for_path (binary_directory);
  g_autoptr (GPtrArray) kept = g_ptr_array_new ();
  for (gchar **entry = entries; *entry; ++entry)
    {
      g_autoptr (GFile) path = g_file_new_for_path (**entry ? *entry : ".");
      if (!g_file_equal (bin, path))
        g_ptr_array_add (kept, *entry);
    }
  g_ptr_array_add (kept, NULL);
  return g_strjoinv (":", (gchar **) kept->pdata);
}
#endif

gchar **
mesh_java_clean_environment (const gchar *binary_directory)
{
  static const gchar *const ignored[] = {
    "JAVA_ARGS",
    "CLASSPATH",
    "CONFIGPATH",
    "JAVA_HOME",
    "JRE_HOME",
    "_JAVA_OPTIONS",
    "JAVA_OPTIONS",
    "JAVA_TOOL_OPTIONS",
    NULL,
  };
  gchar **environment = g_get_environ ();
  g_auto (GStrv) names = g_strdupv (environment);
  for (gchar **name = names; *name; ++name)
    {
      gchar *separator = strchr (*name, '=');
      if (!separator)
        continue;
      *separator = 0;
      if (g_strv_contains (ignored, *name) || g_str_has_prefix (*name, "QT_")
#if defined(__linux__) || defined(__FreeBSD__)
          || g_str_has_prefix (*name, "LD_")
#endif
      )
        environment = g_environ_unsetenv (environment, *name);
    }
#if defined(__linux__) || defined(__FreeBSD__)
  const gchar *modifiers = g_environ_getenv (environment, "XMODIFIERS");
  if (modifiers && strstr (modifiers, "@im=ibus"))
    {
      g_auto (GStrv) parts = g_strsplit (modifiers, "@im=ibus", -1);
      g_autofree gchar *updated = g_strjoinv ("", parts);
      environment = g_environ_setenv (environment, "XMODIFIERS", updated, TRUE);
    }
  const gchar *game_preload = g_environ_getenv (environment, "GAME_PRELOAD");
  if (game_preload)
    {
      g_autofree gchar *value = g_strdup (game_preload);
      environment = g_environ_unsetenv (environment, "GAME_PRELOAD");
      environment = g_environ_setenv (environment, "LD_PRELOAD", value, TRUE);
    }
  const gchar *game_library_path = g_environ_getenv (environment, "GAME_LIBRARY_PATH");
  if (game_library_path)
    {
      g_autofree gchar *value = clean_library_path (game_library_path, binary_directory);
      environment = g_environ_unsetenv (environment, "GAME_LIBRARY_PATH");
      environment = g_environ_setenv (environment, "LD_LIBRARY_PATH", value, TRUE);
    }
#ifdef __linux__
  else
    environment = g_environ_setenv (environment, "LD_LIBRARY_PATH", "", TRUE);
#endif
#else
  (void) binary_directory;
#endif
  return environment;
}

const gchar *
mesh_java_binary_name (void)
{
#ifdef G_OS_WIN32
  return "javaw.exe";
#else
  return "java";
#endif
}

gchar *
mesh_java_find_launch_jar (const gchar *launcher_binary_directory, const gchar *name)
{
  const gchar *override = NULL;
  if (g_str_equal (name, "JavaCheck.jar"))
    override = g_getenv ("MESH_JAVA_CHECK_JAR");
  else if (g_str_equal (name, "MeshLaunch.jar"))
    override = g_getenv ("MESH_JAVA_LAUNCH_JAR");
  if (override && g_path_is_absolute (override) && g_file_test (override, G_FILE_TEST_IS_REGULAR))
    return g_strdup (override);
  static const gchar *const locations[] = {
    ".", "jars", "../jars", "../Resources/jars", "../share/meshmc/jars", "../Resources/share/meshmc/jars"
  };
  for (guint i = 0; launcher_binary_directory && *launcher_binary_directory && i < G_N_ELEMENTS (locations); ++i)
    {
      g_autofree gchar *path = g_build_filename (launcher_binary_directory, locations[i], name, NULL);
      if (g_file_test (path, G_FILE_TEST_IS_REGULAR))
        return g_canonicalize_filename (path, NULL);
    }
#ifdef MESH_JAVA_INSTALL_JARS
  g_autofree gchar *installed = g_build_filename (MESH_JAVA_INSTALL_JARS, name, NULL);
  if (g_file_test (installed, G_FILE_TEST_IS_REGULAR))
    return g_steal_pointer (&installed);
#endif
  for (const gchar *const *dir = g_get_system_data_dirs (); *dir; ++dir)
    {
      g_autofree gchar *path = g_build_filename (*dir, "meshmc", "jars", name, NULL);
      if (g_file_test (path, G_FILE_TEST_IS_REGULAR))
        return g_steal_pointer (&path);
    }
  return NULL;
}

gchar *
mesh_java_find_checker_jar (const gchar *launcher_binary_directory)
{
  return mesh_java_find_launch_jar (launcher_binary_directory, "JavaCheck.jar");
}

gchar *
mesh_java_managed_root (MeshSettings *settings)
{
  g_autoptr (GVariant) value = settings ? mesh_settings_get (settings, "JavaDir") : NULL;
  g_autofree gchar *configured = value && g_variant_is_of_type (value, G_VARIANT_TYPE_STRING) ? g_variant_dup_string (value, NULL) : g_strdup ("");
  return g_canonicalize_filename (*g_strstrip (configured) ? configured : "java", NULL);
}

typedef struct
{
  GPtrArray *paths;
  GHashTable *seen;
} Candidates;

static void
add_candidate (Candidates *candidates, const gchar *path)
{
  g_autoptr (GFile) file = g_file_new_for_path (path);
  g_autoptr (GFileInfo) info = g_file_query_info (file, "standard::type,access::can-execute,id::file", G_FILE_QUERY_INFO_NONE, NULL, NULL);
  if (!info || g_file_info_get_file_type (info) != G_FILE_TYPE_REGULAR)
    return;
#ifndef G_OS_WIN32
  if (!g_file_info_get_attribute_boolean (info, G_FILE_ATTRIBUTE_ACCESS_CAN_EXECUTE))
    return;
#endif
  const gchar *identity = g_file_info_get_attribute_string (info, G_FILE_ATTRIBUTE_ID_FILE);
  g_autofree gchar *absolute = g_file_get_path (file);
  if (g_hash_table_add (candidates->seen, g_strdup (identity ? identity : absolute)))
    g_ptr_array_add (candidates->paths, g_steal_pointer (&absolute));
}

static GPtrArray *
children (GFile *root, const gchar *attributes)
{
  GPtrArray *list = g_ptr_array_new_with_free_func (g_object_unref);
  g_autoptr (GFileEnumerator) entries = g_file_enumerate_children (root, attributes,
                                                                   G_FILE_QUERY_INFO_NOFOLLOW_SYMLINKS, NULL, NULL);
  if (entries)
    {
      GFileInfo *info;
      while ((info = g_file_enumerator_next_file (entries, NULL, NULL)))
        g_ptr_array_add (list, info);
    }
  return list;
}

static gint
compare_names (gconstpointer a, gconstpointer b)
{
  return g_strcmp0 (g_file_info_get_name (*(GFileInfo *const *) a), g_file_info_get_name (*(GFileInfo *const *) b));
}

static gboolean
is_java_binary (const gchar *name)
{
#ifdef G_OS_WIN32
  return g_ascii_strcasecmp (name, mesh_java_binary_name ()) == 0;
#else
  return g_str_equal (name, mesh_java_binary_name ());
#endif
}

static void
collect_binaries (GFile *root, gboolean inside_bin, gboolean managed, Candidates *candidates, gchar **first, guint depth)
{
  if (depth > 64)
    return;
  g_autoptr (GPtrArray) list = children (root, "standard::name,standard::type,standard::is-hidden");
  g_ptr_array_sort (list, compare_names);
  for (guint i = 0; i < list->len; ++i)
    {
      GFileInfo *info = list->pdata[i];
      if (g_file_info_get_is_hidden (info))
        continue;
      const gchar *name = g_file_info_get_name (info);
      g_autoptr (GFile) child = g_file_get_child (root, name);
      const GFileType type = g_file_info_get_file_type (info);
      if (type == G_FILE_TYPE_DIRECTORY)
        collect_binaries (child, g_str_equal (name, "bin"), managed, candidates, first, depth + 1);
      else if ((type == G_FILE_TYPE_REGULAR || (!managed && type == G_FILE_TYPE_SYMBOLIC_LINK)) &&
               is_java_binary (name))
        {
          g_autofree gchar *path = g_file_get_path (child);
          if (managed)
            {
              if (inside_bin)
                add_candidate (candidates, path);
            }
          else if (g_file_test (path, G_FILE_TEST_IS_REGULAR))
            {
              if (inside_bin)
                {
                  g_free (*first);
                  *first = g_steal_pointer (&path);
                  return;
                }
              else if (!*first)
                *first = g_steal_pointer (&path);
            }
        }
      if (!managed && *first)
        {
          g_autofree gchar *parent = g_path_get_dirname (*first);
          g_autofree gchar *basename = g_path_get_basename (parent);
          if (g_str_equal (basename, "bin"))
            return;
        }
    }
}

gchar *
mesh_java_find_binary (const gchar *directory)
{
  g_autoptr (GFile) root = g_file_new_for_path (directory);
  gchar *first = NULL;
  collect_binaries (root, FALSE, FALSE, NULL, &first, 0);
  return first;
}

static void
add_home (Candidates *candidates, const gchar *home)
{
  if (!home || !*home)
    return;
  g_autofree gchar *jre = g_build_filename (home, "jre", "bin", mesh_java_binary_name (), NULL);
  g_autofree gchar *jdk = g_build_filename (home, "bin", mesh_java_binary_name (), NULL);
  add_candidate (candidates, jre);
  add_candidate (candidates, jdk);
}

static void
scan_homes (Candidates *candidates, const gchar *directory, const gchar *suffix)
{
  g_autoptr (GFile) root = g_file_new_for_path (directory);
  g_autoptr (GPtrArray) list = children (root, "standard::name,standard::type");
  g_ptr_array_sort (list, compare_names);
  for (guint i = 0; i < list->len; ++i)
    {
      GFileInfo *info = list->pdata[i];
      if (g_file_info_get_file_type (info) != G_FILE_TYPE_DIRECTORY)
        continue;
      g_autofree gchar *home = g_build_filename (directory, g_file_info_get_name (info), suffix, NULL);
      add_home (candidates, home);
#ifdef __APPLE__
      g_autofree gchar *legacy = g_build_filename (directory, g_file_info_get_name (info), "Contents", "Commands", "java", NULL);
      add_candidate (candidates, legacy);
#endif
    }
}

#ifdef G_OS_WIN32
static void
scan_registry (Candidates *candidates, const gchar *path, const gchar *value, const gchar *suffix, REGSAM view)
{
  g_autofree gunichar2 *key_path = g_utf8_to_utf16 (path, -1, NULL, NULL, NULL);
  g_autofree gunichar2 *value_name = g_utf8_to_utf16 (value, -1, NULL, NULL, NULL);
  HKEY vendor;
  if (RegOpenKeyExW (HKEY_LOCAL_MACHINE, (LPCWSTR) key_path, 0, KEY_READ | view, &vendor) != ERROR_SUCCESS)
    return;
  for (DWORD i = 0;; ++i)
    {
      WCHAR version[256];
      DWORD length = G_N_ELEMENTS (version);
      if (RegEnumKeyExW (vendor, i, version, &length, NULL, NULL, NULL, NULL) != ERROR_SUCCESS)
        break;
      g_autofree gchar *name = g_utf16_to_utf8 ((const gunichar2 *) version, length, NULL, NULL, NULL);
      g_autofree gchar *subkey = g_strconcat (name, suffix, NULL);
      g_autofree gunichar2 *wide = g_utf8_to_utf16 (subkey, -1, NULL, NULL, NULL);
      DWORD size = 0;
      if (RegGetValueW (vendor, (LPCWSTR) wide, (LPCWSTR) value_name, RRF_RT_REG_SZ, NULL, NULL, &size) == ERROR_SUCCESS)
        {
          g_autofree BYTE *buffer = g_malloc0 ((gsize) size + sizeof (WCHAR));
          if (RegGetValueW (vendor, (LPCWSTR) wide, (LPCWSTR) value_name, RRF_RT_REG_SZ, NULL, buffer, &size) == ERROR_SUCCESS)
            {
              g_autofree gchar *home = g_utf16_to_utf8 ((const gunichar2 *) buffer, -1, NULL, NULL, NULL);
              add_home (candidates, home);
            }
        }
    }
  RegCloseKey (vendor);
}
#endif

gchar **
mesh_java_find_paths (const gchar *managed_root)
{
  g_autoptr (GPtrArray) paths = g_ptr_array_new_with_free_func (g_free);
  g_autoptr (GHashTable) seen = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, NULL);
  Candidates candidates = { .paths = paths, .seen = seen };
  g_autofree gchar *from_path = g_find_program_in_path (mesh_java_binary_name ());
  if (from_path)
    add_candidate (&candidates, from_path);
#ifdef G_OS_WIN32
  const struct
  {
    const gchar *path;
    const gchar *value;
    const gchar *suffix;
  } keys[] = {
    { "JavaSoft\\Java Runtime Environment", "JavaHome", "" },
    { "JavaSoft\\Java Development Kit", "JavaHome", "" },
    { "JavaSoft\\JRE", "JavaHome", "" },
    { "JavaSoft\\JDK", "JavaHome", "" },
    { "AdoptOpenJDK\\JRE", "Path", "\\hotspot\\MSI" },
    { "AdoptOpenJDK\\JDK", "Path", "\\hotspot\\MSI" },
    { "Eclipse Foundation\\JDK", "Path", "\\hotspot\\MSI" },
    { "Eclipse Adoptium\\JRE", "Path", "\\hotspot\\MSI" },
    { "Eclipse Adoptium\\JDK", "Path", "\\hotspot\\MSI" },
    { "Microsoft\\JDK", "Path", "\\hotspot\\MSI" },
    { "Azul Systems\\Zulu", "InstallationPath", "" },
    { "BellSoft\\Liberica", "InstallationPath", "" },
  };
  const REGSAM views[] = { KEY_WOW64_64KEY, KEY_WOW64_32KEY };
  for (guint i = 0; i < G_N_ELEMENTS (views); ++i)
    for (guint k = 0; k < G_N_ELEMENTS (keys); ++k)
      {
        g_autofree gchar *key = g_strconcat ("SOFTWARE\\", keys[k].path, NULL);
        scan_registry (&candidates, key, keys[k].value, keys[k].suffix, views[i]);
      }
  for (guint i = 0; i < 2; ++i)
    {
      const gchar *programs = g_getenv (i == 0 ? "ProgramFiles" : "ProgramFiles(x86)");
      if (programs)
        {
          g_autofree gchar *java = g_build_filename (programs, "Java", NULL);
          scan_homes (&candidates, java, "");
        }
    }
#elif defined(__APPLE__)
  const gchar *locations[] = { "/Library/Java/JavaVirtualMachines", "/System/Library/Java/JavaVirtualMachines" };
  for (guint i = 0; i < G_N_ELEMENTS (locations); ++i)
    scan_homes (&candidates, locations[i], "Contents/Home");
  g_autofree gchar *user = g_build_filename (g_get_home_dir (), "Library", "Java", "JavaVirtualMachines", NULL);
  scan_homes (&candidates, user, "Contents/Home");
  add_home (&candidates, "/Library/Internet Plug-Ins/JavaAppletPlugin.plugin/Contents/Home");
  add_home (&candidates, "/Applications/Xcode.app/Contents/Applications/Application Loader.app/Contents/MacOS/itms/java");
  add_candidate (&candidates, "/System/Library/Frameworks/JavaVM.framework/Versions/Current/Commands/java");
#else
  const gchar *locations[] = { "/usr/java", "/usr/lib/jvm", "/usr/lib64/jvm", "/usr/lib32/jvm", "/opt/jdk", "/opt/jdks", "/usr/local/openjdk" };
  for (guint i = 0; i < G_N_ELEMENTS (locations); ++i)
    scan_homes (&candidates, locations[i], "");
  add_home (&candidates, "/app/jdk");
  add_home (&candidates, "/app/jre");
#endif
  if (managed_root && *managed_root)
    {
      g_autoptr (GFile) root = g_file_new_for_path (managed_root);
      collect_binaries (root, FALSE, TRUE, &candidates, NULL, 0);
    }
  g_ptr_array_add (paths, NULL);
  return (gchar **) g_ptr_array_free (g_steal_pointer (&paths), FALSE);
}
