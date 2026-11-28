#pragma once

#include <libsoup/soup.h>
#include "java/download/JavaRuntime.h"
#include "net/NetJob.h"

typedef enum
{
    MESH_JAVA_DOWNLOAD_MANIFEST,
    MESH_JAVA_DOWNLOAD_ARCHIVE,
    MESH_JAVA_DOWNLOAD_FILES,
    MESH_JAVA_DOWNLOAD_INSTALLING
} MeshJavaDownloadStage;

typedef void (*MeshJavaDownloadProgress)(MeshJavaDownloadStage stage, guint index, MeshNetPartState state,
                                          guint64 received, gint64 total, gpointer data);

void mesh_java_download_async(SoupSession *session, const MeshJavaRuntime *runtime, const gchar *destination,
                              GCancellable *cancellable, MeshJavaDownloadProgress progress, gpointer progress_data,
                              GAsyncReadyCallback callback, gpointer data);
/* Returns the installed Java path. A failure preserves an existing installation. */
gchar *mesh_java_download_finish(GAsyncResult *result, GError **error);
