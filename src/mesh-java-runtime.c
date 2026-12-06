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

#include "mesh-java-runtime.h"
#include "mesh-json.h"

const gchar *
mesh_java_runtime_os (void)
{
#if defined(G_OS_WIN32)
#if defined(__aarch64__) || defined(_M_ARM64)
  return "windows-arm64";
#else
  return "windows-x64";
#endif
#elif defined(__APPLE__)
#if defined(__aarch64__) || defined(__arm64__)
  return "mac-os-arm64";
#else
  return "mac-os-x64";
#endif
#elif defined(__linux__)
#if defined(__aarch64__)
  return "linux-arm64";
#elif defined(__riscv) && __riscv_xlen == 64
  return "linux-riscv64";
#else
  return "linux-x64";
#endif
#else
  return "unknown";
#endif
}

const MeshJavaProvider *
mesh_java_runtime_providers (guint *count)
{
  static const MeshJavaProvider providers[] = {
    { "net.adoptium.java", "Eclipse Adoptium", "adoptium" },
    { "com.azul.java", "Azul Zulu", "azul" },
    { "com.ibm.java", "IBM Semeru (OpenJ9)", "openj9_hex_custom" },
    { "net.minecraft.java", "Mojang", "mojang" },
  };
  if (count)
    *count = G_N_ELEMENTS (providers);
  return providers;
}

gchar *
mesh_java_runtime_format_version (const MeshJavaRuntimeVersion *version)
{
  if (version->build > 0)
    return g_strdup_printf ("%d.%d.%d+%d", version->major, version->minor, version->security, version->build);
  return g_strdup_printf ("%d.%d.%d", version->major, version->minor, version->security);
}

MeshJavaRuntime *
mesh_java_runtime_copy (const MeshJavaRuntime *runtime)
{
  MeshJavaRuntime *copy = g_new0 (MeshJavaRuntime, 1);
  copy->name = g_strdup (runtime->name);
  copy->url = g_strdup (runtime->url);
  copy->checksum_hash = g_strdup (runtime->checksum_hash);
  copy->checksum_type = g_strdup (runtime->checksum_type);
  copy->download_type = g_strdup (runtime->download_type);
  copy->package_type = g_strdup (runtime->package_type);
  copy->release_time = g_strdup (runtime->release_time);
  copy->runtime_os = g_strdup (runtime->runtime_os);
  copy->vendor = g_strdup (runtime->vendor);
  copy->version = runtime->version;
  return copy;
}

void
mesh_java_runtime_free (MeshJavaRuntime *runtime)
{
  if (!runtime)
    return;
  g_free (runtime->name);
  g_free (runtime->url);
  g_free (runtime->checksum_hash);
  g_free (runtime->checksum_type);
  g_free (runtime->download_type);
  g_free (runtime->package_type);
  g_free (runtime->release_time);
  g_free (runtime->runtime_os);
  g_free (runtime->vendor);
  g_free (runtime);
}

void
mesh_java_runtime_index_entry_free (MeshJavaRuntimeIndexEntry *entry)
{
  if (!entry)
    return;
  g_free (entry->uid);
  g_free (entry->version_id);
  g_free (entry->name);
  g_free (entry->sha256);
  g_free (entry->release_time);
  g_free (entry);
}

static gchar *
read_string (JsonObject *object, const gchar *key)
{
  const gchar *text = object ? mesh_json_require_string (json_object_get_member (object, key), key, NULL) : NULL;
  return g_strdup (text ? text : "");
}

static gint
read_int (JsonObject *object, const gchar *key)
{
  gint64 value = 0;
  if (object)
    mesh_json_require_integer (json_object_get_member (object, key), key, 0, G_MAXINT, &value, NULL);
  return value;
}

static MeshJavaRuntime *
parse_runtime (JsonObject *object)
{
  MeshJavaRuntime *runtime = g_new0 (MeshJavaRuntime, 1);
  runtime->name = read_string (object, "name");
  runtime->url = read_string (object, "url");
  runtime->download_type = read_string (object, "downloadType");
  runtime->package_type = read_string (object, "packageType");
  runtime->release_time = read_string (object, "releaseTime");
  runtime->runtime_os = read_string (object, "runtimeOS");
  runtime->vendor = read_string (object, "vendor");
  JsonObject *checksum = mesh_json_require_object (json_object_get_member (object, "checksum"), "checksum", NULL);
  runtime->checksum_hash = read_string (checksum, "hash");
  runtime->checksum_type = read_string (checksum, "type");
  JsonObject *version = mesh_json_require_object (json_object_get_member (object, "version"), "version", NULL);
  runtime->version = (MeshJavaRuntimeVersion){
    read_int (version, "major"), read_int (version, "minor"), read_int (version, "security"), read_int (version, "build")
  };
  return runtime;
}

GPtrArray *
mesh_java_runtime_parse (JsonObject *object, GError **error)
{
  JsonArray *items = mesh_json_require_array (json_object_get_member (object, "runtimes"), "runtimes", error);
  if (!items)
    return NULL;
  g_autoptr (GPtrArray) entries = g_ptr_array_new_with_free_func ((GDestroyNotify) mesh_java_runtime_free);
  for (guint i = 0; i < json_array_get_length (items); ++i)
    {
      JsonObject *item = mesh_json_require_object (json_array_get_element (items, i), "runtime", error);
      if (!item)
        return NULL;
      g_ptr_array_add (entries, parse_runtime (item));
    }
  return g_steal_pointer (&entries);
}

GPtrArray *
mesh_java_runtime_parse_index (JsonObject *object, const gchar *uid, GError **error)
{
  JsonArray *items = mesh_json_require_array (json_object_get_member (object, "versions"), "versions", error);
  if (!items)
    return NULL;
  g_autoptr (GPtrArray) entries = g_ptr_array_new_with_free_func ((GDestroyNotify) mesh_java_runtime_index_entry_free);
  for (guint i = 0; i < json_array_get_length (items); ++i)
    {
      JsonObject *item = mesh_json_require_object (json_array_get_element (items, i), "Java version", error);
      if (!item)
        return NULL;
      MeshJavaRuntimeIndexEntry *entry = g_new0 (MeshJavaRuntimeIndexEntry, 1);
      entry->uid = g_strdup (uid);
      entry->name = read_string (object, "name");
      entry->version_id = read_string (item, "version");
      entry->sha256 = read_string (item, "sha256");
      entry->release_time = read_string (item, "releaseTime");
      mesh_json_require_boolean (json_object_get_member (item, "recommended"), "recommended", &entry->recommended, NULL);
      g_ptr_array_add (entries, entry);
    }
  return g_steal_pointer (&entries);
}
