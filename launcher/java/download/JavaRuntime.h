#pragma once

#include <json-glib/json-glib.h>

typedef struct
{
    gint major;
    gint minor;
    gint security;
    gint build;
} MeshJavaRuntimeVersion;

typedef struct
{
    gchar *name;
    gchar *url;
    gchar *checksum_hash;
    gchar *checksum_type;
    gchar *download_type;
    gchar *package_type;
    gchar *release_time;
    gchar *runtime_os;
    gchar *vendor;
    MeshJavaRuntimeVersion version;
} MeshJavaRuntime;

typedef struct
{
    gchar *uid;
    gchar *version_id;
    gchar *name;
    gchar *sha256;
    gchar *release_time;
    gboolean recommended;
} MeshJavaRuntimeIndexEntry;

typedef struct
{
    const gchar *uid;
    const gchar *name;
    const gchar *icon_name;
} MeshJavaProvider;

const gchar *mesh_java_runtime_os(void);
const MeshJavaProvider *mesh_java_runtime_providers(guint *count);
gchar *mesh_java_runtime_format_version(const MeshJavaRuntimeVersion *version);
MeshJavaRuntime *mesh_java_runtime_copy(const MeshJavaRuntime *runtime);
void mesh_java_runtime_free(MeshJavaRuntime *runtime);
void mesh_java_runtime_index_entry_free(MeshJavaRuntimeIndexEntry *entry);
GPtrArray *mesh_java_runtime_parse(JsonObject *object, GError **error);
GPtrArray *mesh_java_runtime_parse_index(JsonObject *object, const gchar *uid, GError **error);

G_DEFINE_AUTOPTR_CLEANUP_FUNC(MeshJavaRuntime, mesh_java_runtime_free)
G_DEFINE_AUTOPTR_CLEANUP_FUNC(MeshJavaRuntimeIndexEntry, mesh_java_runtime_index_entry_free)
