#pragma once

#include "meta/JsonFormat.h"

typedef struct _MeshVersionFile MeshVersionFile;

/* The document contains normalized launch fields and retains unknown keys.
 * Accessors return borrowed data unless a new reference is documented. */
MeshVersionFile *mesh_version_file_new(JsonObject *document, GPtrArray *requires, GPtrArray *conflicts,
                                       GPtrArray *warnings);
MeshVersionFile *mesh_version_file_ref(MeshVersionFile *file);
void mesh_version_file_unref(MeshVersionFile *file);
JsonObject *mesh_version_file_document(MeshVersionFile *file);
const gchar *mesh_version_file_string(MeshVersionFile *file, const gchar *key);
GPtrArray *mesh_version_file_requires(MeshVersionFile *file);
GPtrArray *mesh_version_file_conflicts(MeshVersionFile *file);
GPtrArray *mesh_version_file_warnings(MeshVersionFile *file);

G_DEFINE_AUTOPTR_CLEANUP_FUNC(MeshVersionFile, mesh_version_file_unref)
