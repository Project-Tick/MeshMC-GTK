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
#if defined(__APPLE__)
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

static const MeshJavaPlatform platforms[] = {
  { "linux-x64", "linux", "x64", "-linux_x64.zip", "linux" },
  { "linux-arm64", "linux", "aarch64", "-linux_aarch64.tar.gz", NULL },
  { "linux-riscv64", "linux", "riscv64", NULL, NULL },
  { "mac-os-x64", "mac", "x64", "-macosx_x64.zip", "mac-os" },
  { "mac-os-arm64", "mac", "aarch64", "-macosx_aarch64.zip", "mac-os-arm64" },
};

const MeshJavaPlatform *
mesh_java_runtime_platform (void)
{
  const gchar *runtime = mesh_java_runtime_os ();
  for (guint i = 0; i < G_N_ELEMENTS (platforms); ++i)
    if (g_str_equal (runtime, platforms[i].runtime))
      return &platforms[i];
  return NULL;
}

gchar *
mesh_java_runtime_release_uri (const MeshJavaPlatform *platform, gboolean openj9, gint major, const gchar *image, guint page_size, guint page)
{
  const gchar *base = openj9 ? "https://api.adoptopenjdk.net" : "https://api.adoptium.net";
  if (!major)
    return g_strconcat (base, "/v3/info/available_releases", NULL);
  return g_strdup_printf ("%s/v3/assets/feature_releases/%d/ga?os=%s&architecture=%s"
                          "&image_type=%s&jvm_impl=%s&heap_size=normal&vendor=%s&page_size=%u&page=%u&sort_order=DESC",
                          base, major, platform->os, platform->arch, image, openj9 ? "openj9" : "hotspot",
                          openj9 ? "ibm" : "eclipse", page_size, page);
}

gchar *
mesh_java_runtime_format_version (const MeshJavaRuntimeVersion *version)
{
  if (version->patch > 0)
    {
      g_autofree gchar *number = g_strdup_printf ("%d.%d.%d.%d", version->major, version->minor, version->security, version->patch);
      return version->build > 0 ? g_strdup_printf ("%s+%d", number, version->build) : g_steal_pointer (&number);
    }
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

GArray *
mesh_java_runtime_parse_release_index (JsonNode *root, GError **error)
{
  JsonObject *object = mesh_json_require_object (root, "Java release index", error);
  JsonArray *releases = object ? mesh_json_require_array (json_object_get_member (object, "available_releases"), "available_releases", error) : NULL;
  if (!releases)
    return NULL;

  g_autoptr (GArray) entries = g_array_new (FALSE, FALSE, sizeof (gint));
  for (guint i = json_array_get_length (releases); i > 0; --i)
    {
      gint64 value;
      if (!mesh_json_require_integer (json_array_get_element (releases, i - 1), "Java version", 1, G_MAXINT, &value, error))
        return NULL;
      gint major = value;
      g_array_append_val (entries, major);
    }
  return g_steal_pointer (&entries);
}

static gboolean
valid_download (const gchar *link, const gchar *checksum, gsize hash_length, const gchar *suffix)
{
  g_autoptr (GUri) uri = g_uri_parse (link, G_URI_FLAGS_NONE, NULL);
  return uri && g_strcmp0 (g_uri_get_scheme (uri), "https") == 0 && g_uri_get_host (uri) && !g_uri_get_userinfo (uri) &&
         strlen (checksum) == hash_length && strspn (checksum, "0123456789abcdefABCDEF") == hash_length &&
         g_str_has_suffix (g_uri_get_path (uri), suffix);
}

static MeshJavaRuntime *
archive_runtime (const MeshJavaRuntimeVersion *version, const gchar *vendor, const gchar *prefix, const gchar *link, const gchar *checksum, const gchar *image)
{
  MeshJavaRuntime *runtime = g_new0 (MeshJavaRuntime, 1);
  g_autofree gchar *number = mesh_java_runtime_format_version (version);
  runtime->name = g_strconcat (prefix, number, NULL);
  runtime->url = g_strdup (link);
  runtime->checksum_hash = g_strdup (checksum);
  runtime->checksum_type = g_strdup ("sha256");
  runtime->download_type = g_strdup ("archive");
  runtime->package_type = g_strdup (image);
  runtime->runtime_os = g_strdup (mesh_java_runtime_os ());
  runtime->vendor = g_strdup (vendor);
  runtime->version = *version;
  return runtime;
}

static MeshJavaRuntime *
release_build (JsonObject *binary, const MeshJavaRuntimeVersion *version, const gchar *os, const gchar *arch, gboolean openj9)
{
  g_autofree gchar *binary_os = read_string (binary, "os");
  g_autofree gchar *binary_arch = read_string (binary, "architecture");
  g_autofree gchar *image = read_string (binary, "image_type");
  if (g_strcmp0 (binary_os, os) != 0 || g_strcmp0 (binary_arch, arch) != 0 ||
      (!g_str_equal (image, "jre") && !g_str_equal (image, "jdk")))
    return NULL;

  JsonObject *package = mesh_json_require_object (json_object_get_member (binary, "package"), "package", NULL);
  g_autofree gchar *link = read_string (package, "link");
  g_autofree gchar *checksum = read_string (package, "checksum");
  if (!valid_download (link, checksum, 64, ".tar.gz") && !valid_download (link, checksum, 64, ".zip"))
    return NULL;
  g_autofree gchar *prefix = g_strconcat (openj9 ? "ibm_semeru-open_" : "eclipse_temurin_", image, NULL);
  return archive_runtime (version, openj9 ? "ibm" : "eclipse", prefix, link, checksum, image);
}

GPtrArray *
mesh_java_runtime_parse_release_builds (JsonArray *releases, gint major, const gchar *os, const gchar *arch, gboolean openj9)
{
  g_autoptr (GPtrArray) entries = g_ptr_array_new_with_free_func ((GDestroyNotify) mesh_java_runtime_free);
  for (guint i = 0; i < json_array_get_length (releases); ++i)
    {
      JsonObject *release = mesh_json_require_object (json_array_get_element (releases, i), "Java release", NULL);
      if (!release)
        continue;
      JsonObject *data = mesh_json_require_object (json_object_get_member (release, "version_data"), "version_data", NULL);
      const MeshJavaRuntimeVersion version = {
        .major = read_int (data, "major"),
        .minor = read_int (data, "minor"),
        .security = read_int (data, "security"),
        .build = read_int (data, "build"),
        .patch = read_int (data, "patch"),
      };
      JsonArray *binaries = mesh_json_require_array (json_object_get_member (release, "binaries"), "binaries", NULL);
      if (version.major != major || !binaries)
        continue;
      for (guint j = 0; j < json_array_get_length (binaries); ++j)
        {
          JsonObject *binary = mesh_json_require_object (json_array_get_element (binaries, j), "binary", NULL);
          g_autoptr (MeshJavaRuntime) runtime = binary ? release_build (binary, &version, os, arch, openj9) : NULL;
          if (runtime)
            {
              runtime->release_time = read_string (release, "timestamp");
              g_ptr_array_add (entries, g_steal_pointer (&runtime));
              break;
            }
        }
    }
  return g_steal_pointer (&entries);
}

static gint
array_number (JsonArray *array, guint index)
{
  gint64 number = 0;
  if (index < json_array_get_length (array))
    mesh_json_require_integer (json_array_get_element (array, index), "Version number", 0, G_MAXINT, &number, NULL);
  return number;
}

GPtrArray *
mesh_java_runtime_parse_zulu (JsonNode *root, const gchar *archive_suffix, GError **error)
{
  JsonArray *packages = mesh_json_require_array (root, "Zulu catalog", error);
  if (!packages)
    return NULL;
  g_autoptr (GPtrArray) builds = g_ptr_array_new_with_free_func ((GDestroyNotify) mesh_java_runtime_free);
  for (guint i = 0; i < json_array_get_length (packages); ++i)
    {
      JsonObject *package = mesh_json_require_object (json_array_get_element (packages, i), "Zulu package", NULL);
      JsonArray *parts = package ? mesh_json_require_array (json_object_get_member (package, "java_version"), "java_version", NULL) : NULL;
      if (!parts || !array_number (parts, 0))
        continue;
      g_autofree gchar *url = read_string (package, "download_url");
      g_autofree gchar *checksum = read_string (package, "sha256_hash");
      if (!valid_download (url, checksum, 64, archive_suffix))
        continue;
      const MeshJavaRuntimeVersion version = {
        .major = array_number (parts, 0),
        .minor = array_number (parts, 1),
        .security = array_number (parts, 2),
        .patch = json_array_get_length (parts) > 4 ? array_number (parts, 3) : 0,
        .build = array_number (parts, json_array_get_length (parts) > 4 ? 4 : 3),
      };
      MeshJavaRuntime *runtime = archive_runtime (&version, "azul", "azul_zulu_jre", url, checksum, "jre");
      g_ptr_array_add (builds, runtime);
    }
  return g_steal_pointer (&builds);
}

static gint
version_number (const gchar *part)
{
  gint64 number = 0;
  if (part)
    g_ascii_string_to_signed (part, 10, 0, G_MAXINT, &number, NULL);
  return number;
}

static MeshJavaRuntimeVersion
mojang_version (gchar *version)
{
  gchar *suffix = strchr (version, '-');
  if (suffix)
    *suffix++ = '\0';
  if (g_str_has_prefix (version, "1.") && strchr (version, '_'))
    {
      g_auto (GStrv) parts = g_strsplit_set (version + 2, "._", -1);
      if (g_strv_length (parts) == 3)
        return (MeshJavaRuntimeVersion){ .major = version_number (parts[0]), .security = version_number (parts[2]), .build = version_number (suffix) };
    }
  gboolean legacy = strchr (version, 'u') != NULL;
  g_auto (GStrv) parts = g_strsplit_set (version, ".u", -1);
  guint length = g_strv_length (parts);
  return (MeshJavaRuntimeVersion){
    .major = length ? version_number (parts[0]) : 0,
    .minor = !legacy && length > 1 ? version_number (parts[1]) : 0,
    .security = legacy && length > 1 ? version_number (parts[1]) : length > 2 ? version_number (parts[2])
                                                                              : 0,
    .patch = suffix && length > 3 ? version_number (parts[3]) : 0,
    .build = suffix ? version_number (suffix) : length > 3 ? version_number (parts[3])
                                                           : 0,
  };
}

static GPtrArray *
parse_mojang (JsonNode *root, const gchar *platform, const gchar *only, GError **error)
{
  JsonObject *catalog = mesh_json_require_object (root, "Minecraft runtime catalog", error);
  if (!catalog)
    return NULL;
  JsonObject *components = mesh_json_require_object (json_object_get_member (catalog, platform), platform, error);
  if (!components)
    return NULL;

  g_autoptr (GPtrArray) builds = g_ptr_array_new_with_free_func ((GDestroyNotify) mesh_java_runtime_free);
  JsonObjectIter cursor;
  const gchar *component;
  JsonNode *node;
  json_object_iter_init (&cursor, components);
  while (json_object_iter_next (&cursor, &component, &node))
    {
      if ((only && !g_str_equal (only, component)) || !g_regex_match_simple ("^[a-z0-9]+(-[a-z0-9]+)*$", component, 0, 0))
        continue;
      JsonArray *entries = mesh_json_require_array (node, component, NULL);
      for (guint i = 0; entries && i < json_array_get_length (entries); ++i)
        {
          JsonObject *entry = mesh_json_require_object (json_array_get_element (entries, i), component, NULL);
          if (!entry)
            continue;
          JsonObject *manifest = mesh_json_require_object (json_object_get_member (entry, "manifest"), "manifest", NULL);
          JsonObject *version = mesh_json_require_object (json_object_get_member (entry, "version"), "version", NULL);
          g_autofree gchar *name = read_string (version, "name");
          g_autofree gchar *url = read_string (manifest, "url");
          g_autofree gchar *checksum = read_string (manifest, "sha1");
          MeshJavaRuntimeVersion number = mojang_version (name);
          if (!number.major || !valid_download (url, checksum, 40, ".json"))
            continue;

          MeshJavaRuntime *runtime = g_new0 (MeshJavaRuntime, 1);
          runtime->name = g_strdup (component);
          runtime->vendor = g_strdup ("mojang");
          runtime->url = g_steal_pointer (&url);
          runtime->release_time = read_string (version, "released");
          runtime->checksum_hash = g_steal_pointer (&checksum);
          runtime->checksum_type = g_strdup ("sha1");
          runtime->download_type = g_strdup ("manifest");
          runtime->package_type = g_strdup ("jre");
          runtime->runtime_os = g_strdup (only ? "mac-os-x64" : mesh_java_runtime_os ());
          runtime->version = number;
          g_ptr_array_add (builds, runtime);
        }
    }
  return g_steal_pointer (&builds);
}

GPtrArray *
mesh_java_runtime_parse_mojang (JsonNode *root, const gchar *platform, GError **error)
{
  return parse_mojang (root, platform, NULL, error);
}

GPtrArray *
mesh_java_runtime_parse_mojang_catalog (JsonNode *root, const gchar *platform, GError **error)
{
  GPtrArray *builds = mesh_java_runtime_parse_mojang (root, platform, error);
  if (!builds || !g_str_equal (platform, "mac-os-arm64"))
    return builds;
  for (guint i = 0; i < builds->len; ++i)
    if (g_str_equal (((MeshJavaRuntime *) builds->pdata[i])->name, "jre-legacy"))
      return builds;
  GPtrArray *legacy = parse_mojang (root, "mac-os", "jre-legacy", NULL);
  if (legacy)
    g_ptr_array_extend_and_steal (builds, legacy);
  return builds;
}

static gint
sort_majors (gconstpointer a, gconstpointer b)
{
  return *(const gint *) b - *(const gint *) a;
}

GArray *
mesh_java_runtime_index_from_builds (const GPtrArray *builds)
{
  GArray *entries = g_array_new (FALSE, FALSE, sizeof (gint));
  g_autoptr (GHashTable) versions = g_hash_table_new (g_direct_hash, g_direct_equal);
  for (guint i = 0; i < builds->len; ++i)
    {
      const MeshJavaRuntime *runtime = builds->pdata[i];
      if (g_hash_table_add (versions, GINT_TO_POINTER (runtime->version.major)))
        g_array_append_val (entries, runtime->version.major);
    }
  g_array_sort (entries, sort_majors);
  return entries;
}
