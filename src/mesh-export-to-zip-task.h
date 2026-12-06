#pragma once

#include "mesh-zip.h"

G_BEGIN_DECLS

/*
 * Export selected files from directory. extra_files maps ZIP names to GBytes.
 * Progress and completion run on the calling thread's main context.
 */
void mesh_export_zip_async (GFile *output, const gchar *directory, const gchar *const *files, const gchar *prefix, const gchar *const *exclude, GHashTable *extra_files, GCancellable *cancellable, MeshZipProgress progress, gpointer progress_data, GAsyncReadyCallback callback, gpointer user_data);
gboolean mesh_export_zip_finish (GFile *output, GAsyncResult *result, GError **error);

gboolean mesh_instance_export_write (const gchar *output, const gchar *root, const gchar *name,
                                    MeshPathFilter exclude, gpointer filter, const MeshZipEntry *icon, GError **error);

G_END_DECLS
