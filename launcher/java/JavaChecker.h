#pragma once

#include <gio/gio.h>
#include "java/JavaVersion.h"

G_BEGIN_DECLS

typedef enum
{
    MESH_JAVA_CHECK_ERROR,
    MESH_JAVA_CHECK_INVALID_DATA,
    MESH_JAVA_CHECK_VALID
} MeshJavaCheckValidity;

typedef struct
{
    gchar *path;
    gchar *architecture;
    MeshJavaVersion version;
    gchar *vendor;
    gchar *stdout_log;
    gchar *stderr_log;
    gint id;
    MeshJavaCheckValidity validity;
} MeshJavaCheckResult;

typedef struct
{
    const gchar *path;
    const gchar *checker_jar;
    const gchar *launcher_binary_directory;
    const gchar *args;
    gint id;
    gint minimum_memory;
    gint maximum_memory;
    gint permgen;
} MeshJavaCheckOptions;

void mesh_java_check_async(const MeshJavaCheckOptions *options, GCancellable *cancellable,
                           GAsyncReadyCallback callback, gpointer data);
MeshJavaCheckResult *mesh_java_check_finish(GAsyncResult *result, GError **error);
void mesh_java_check_result_free(MeshJavaCheckResult *result);

G_DEFINE_AUTOPTR_CLEANUP_FUNC(MeshJavaCheckResult, mesh_java_check_result_free)

G_END_DECLS
